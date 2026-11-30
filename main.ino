#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <Wire.h>

// ESP32 DevKit V1. Monitor serial: 115200 baudios y final de linea LF o CRLF.
enum Estado { CALC_OK, SINTAXIS, DIVISION_CERO, RAIZ_NEGATIVA, FUERA_RANGO };

void espacios(const char *&p) {
  while (isspace(static_cast<unsigned char>(*p))) ++p;
}

// Valida el token antes de strtod: no admite nan, inf ni numeros hexadecimales.
bool numero(const char *&p, double &valor) {
  espacios(p);
  const char *inicio = p;
  if (*p == '+' || *p == '-') ++p;
  bool digitos = false;
  while (isdigit(static_cast<unsigned char>(*p))) { digitos = true; ++p; }
  if (*p == '.') {
    ++p;
    while (isdigit(static_cast<unsigned char>(*p))) { digitos = true; ++p; }
  }
  if (!digitos) return false;
  if (*p == 'e' || *p == 'E') {
    ++p;
    if (*p == '+' || *p == '-') ++p;
    const char *exponente = p;
    while (isdigit(static_cast<unsigned char>(*p))) ++p;
    if (p == exponente) return false;
  }
  char *fin;
  errno = 0;
  valor = strtod(inicio, &fin);
  return fin == p && errno != ERANGE && isfinite(valor);
}

Estado calcular(const char *entrada, double &resultado) {
  char texto[128];
  if (strlen(entrada) >= sizeof(texto)) return SINTAXIS;
  strcpy(texto, entrada);
  for (char *c = texto; *c; ++c) if (*c == ',') *c = '.';
  const char *p = texto;
  espacios(p);
  double a, b;
  bool raiz = strncmp(p, "raiz", 4) == 0 || strncmp(p, "sqrt", 4) == 0;
  if (raiz) {
    p += 4;
    if (*p != '(' && !isspace(static_cast<unsigned char>(*p))) return SINTAXIS;
    espacios(p);
    bool parentesis = *p == '(';
    if (parentesis) ++p;
    if (!numero(p, a)) return SINTAXIS;
    espacios(p);
    if (parentesis) { if (*p != ')') return SINTAXIS; ++p; }
    espacios(p);
    if (*p) return SINTAXIS;
    if (a < 0) return RAIZ_NEGATIVA;
    resultado = sqrt(a);
  } else {
    if (!numero(p, a)) return SINTAXIS;
    espacios(p);
    char operacion = *p;
    if (!strchr("+-*/xX", operacion) || !operacion) return SINTAXIS;
    ++p;
    if (!numero(p, b)) return SINTAXIS;
    espacios(p);
    if (*p) return SINTAXIS;
    switch (operacion) {
      case '+': resultado = a + b; break;
      case '-': resultado = a - b; break;
      case '*': case 'x': case 'X': resultado = a * b; break;
      case '/':
        if (b == 0) return DIVISION_CERO;
        resultado = a / b;
        break;
    }
  }
  if (!isfinite(resultado)) return FUERA_RANGO;
  if (resultado == 0) resultado = 0; // Evita mostrar -0.
  return CALC_OK;
}

const char *mensaje(Estado estado) {
  switch (estado) {
    case DIVISION_CERO: return "division por cero";
    case RAIZ_NEGATIVA: return "la raiz de un negativo no es real";
    case FUERA_RANGO: return "resultado fuera del rango de double";
    default: return "entrada invalida o numero fuera de rango; escribe ayuda";
  }
}

struct Caso { const char *entrada; Estado estado; double esperado; };
const Caso casos[] = {
  {"12 + 8", CALC_OK, 20}, {"12.5 + 3.25", CALC_OK, 15.75},
  {"0.1 + 0.2", CALC_OK, 0.3}, {"-5 + 2", CALC_OK, -3},
  {"12 - 8", CALC_OK, 4}, {"2.5 - 7.75", CALC_OK, -5.25},
  {"-3 - -2", CALC_OK, -1}, {"6 * 7", CALC_OK, 42},
  {"1.5 * 2.4", CALC_OK, 3.6}, {"-2.5 x 4", CALC_OK, -10},
  {"8 / 2", CALC_OK, 4}, {"7 / 2", CALC_OK, 3.5},
  {"7.5 / 2.5", CALC_OK, 3}, {"1 / 3", CALC_OK, 1.0/3},
  {"raiz 81", CALC_OK, 9}, {"sqrt(2.25)", CALC_OK, 1.5},
  {"raiz 2", CALC_OK, 1.4142135623730951}, {"raiz 0", CALC_OK, 0},
  {"  1,25 + 2,5  ", CALC_OK, 3.75}, {".5 * -2", CALC_OK, -1},
  {"1e-3 / 2", CALC_OK, 0.0005}, {"0 / -3", CALC_OK, 0},
  {"5 / 0", DIVISION_CERO, 0}, {"0 / -0.0", DIVISION_CERO, 0},
  {"raiz -4", RAIZ_NEGATIVA, 0}, {"sqrt(-0.25)", RAIZ_NEGATIVA, 0},
  {"", SINTAXIS, 0}, {"2 +", SINTAXIS, 0},
  {"2 + 3 basura", SINTAXIS, 0}, {"1.2.3 + 4", SINTAXIS, 0},
  {"2 + 3 * 4", SINTAXIS, 0}, {"sqrt(9", SINTAXIS, 0},
  {"nan + 2", SINTAXIS, 0}, {"0x10 + 1", SINTAXIS, 0},
  {"1e999 + 1", SINTAXIS, 0}, {"1e308 * 1e308", FUERA_RANGO, 0},
  {"1e + 2", SINTAXIS, 0}, {"raiz", SINTAXIS, 0}
};

void pruebas() {
  unsigned aprobadas = 0;
  for (const Caso &caso : casos) {
    double valor = 0;
    Estado estado = calcular(caso.entrada, valor);
    bool pasa = estado == caso.estado &&
      (estado != CALC_OK || fabs(valor - caso.esperado) <= 1e-12 * fmax(1, fabs(caso.esperado)));
    if (pasa) ++aprobadas;
    Serial.printf("%s | %s", pasa ? "PASS" : "FAIL", caso.entrada);
    if (estado == CALC_OK) Serial.printf(" = %.12g\n", valor);
    else Serial.printf(" -> %s\n", mensaje(estado));
  }
  Serial.printf("PRUEBAS: %u/%u aprobadas\n", aprobadas,
                static_cast<unsigned>(sizeof(casos) / sizeof(casos[0])));
}

void ayuda() {
  Serial.println("CALCULADORA ESP32 | C++ | 115200 baudios");
  Serial.println("Una operacion por linea, luego Enviar/Enter:");
  Serial.println("  12.5 + 3   |   2 - 7.25   |   1.5 * 4   |   7 / 2");
  Serial.println("  raiz 2.25  |   sqrt(81)");
  Serial.println("Acepta negativos y punto o coma decimal (sin separador de miles).");
  Serial.println("Comandos: ayuda | pruebas. Maximo 127 caracteres por linea.");
  Serial.println("Resultados: hasta 12 cifras significativas; aritmetica double aproximada.");
}

char linea[128];
size_t longitud = 0;
bool demasiadoLarga = false;

// LCD HD44780 + PCF8574, sin bibliotecas externas. SDA=21, SCL=22.
void lcdNibble(uint8_t dato) {
  Wire.beginTransmission(0x27);
  Wire.write(dato | 0x08); Wire.write(dato | 0x0c); Wire.write(dato | 0x08);
  Wire.endTransmission();
  delayMicroseconds(50);
}

void lcdByte(uint8_t dato, bool texto = false) {
  uint8_t alto = (dato & 0xf0) | (texto ? 1 : 0) | 0x08;
  uint8_t bajo = (dato << 4) | (texto ? 1 : 0) | 0x08;
  // Una transaccion por caracter evita bloquear la lectura del teclado.
  Wire.beginTransmission(0x27);
  Wire.write(alto); Wire.write(alto | 4); Wire.write(alto);
  Wire.write(bajo); Wire.write(bajo | 4); Wire.write(bajo);
  Wire.endTransmission();
  delayMicroseconds(50);
}

String filaSuperior, filaInferior;
void pantalla(String arriba, String abajo) {
  if (arriba.length() > 16) arriba = arriba.substring(arriba.length() - 16);
  if (abajo.length() > 16) abajo = abajo.substring(0, 16);
  filaSuperior = arriba; filaInferior = abajo;
  lcdByte(0x80);
  for (unsigned i = 0; i < 16; ++i) lcdByte(i < arriba.length() ? arriba[i] : ' ', true);
  lcdByte(0xc0);
  for (unsigned i = 0; i < 16; ++i) lcdByte(i < abajo.length() ? abajo[i] : ' ', true);
}

String formato(double valor, unsigned precision = 12) {
  char texto[32];
  snprintf(texto, sizeof(texto), "%.*g", precision, valor == 0 ? 0 : valor);
  return String(texto);
}

String formatoPantalla(double valor) {
  unsigned precision = 12;
  String texto = formato(valor, precision);
  while (texto.length() > 14 && precision > 1) texto = formato(valor, --precision);
  return texto; // Reserva dos columnas para '= ' sin cortar el exponente.
}

String numeroUI = "0";
double memoriaUI = 0;
char pendienteUI = 0;
bool empezarUI = true, falloUI = false;

void actualizarEntrada() {
  String titulo = pendienteUI ? formato(memoriaUI) + " " + pendienteUI : "CALCULADORA";
  pantalla(titulo, numeroUI.length() > 16 ? formatoPantalla(strtod(numeroUI.c_str(), nullptr)) : numeroUI);
}

void limpiarUI() {
  numeroUI = "0"; memoriaUI = 0; pendienteUI = 0;
  empezarUI = true; falloUI = false;
  actualizarEntrada();
}

bool evaluarUI(const String &expresion) {
  double valor = 0;
  Estado estado = calcular(expresion.c_str(), valor);
  if (estado != CALC_OK) {
    falloUI = true;
    const char *error = estado == DIVISION_CERO ? "ERROR: DIV / 0" :
      estado == RAIZ_NEGATIVA ? "ERROR: RAIZ < 0" : "ERROR: RANGO";
    pantalla(error, "AC: reiniciar");
    Serial.printf("TECLADO ERROR: %s\n", mensaje(estado));
    return false;
  }
  numeroUI = formato(valor, 17); // Conserva double al continuar con el resultado.
  pantalla(expresion, "= " + formatoPantalla(valor));
  Serial.printf("TECLADO: %s = %.12g\n", expresion.c_str(), valor);
  return true;
}

void teclaUI(char tecla) {
  if (tecla == 'c') { limpiarUI(); return; }
  if (falloUI) {
    if ((tecla >= '0' && tecla <= '9') || tecla == '.') limpiarUI();
    else return;
  }
  if ((tecla >= '0' && tecla <= '9') || tecla == '.') {
    if (empezarUI) { numeroUI = "0"; empezarUI = false; }
    if (tecla == '.') {
      if (numeroUI.indexOf('.') < 0) numeroUI += '.';
    } else if (numeroUI == "0") numeroUI = String(tecla);
    else if (numeroUI == "-0") numeroUI = "-" + String(tecla);
    else if (numeroUI.length() < 14) numeroUI += tecla;
    actualizarEntrada();
  } else if (tecla == 'd') {
    if (empezarUI) numeroUI = "0";
    else if (numeroUI.length()) numeroUI.remove(numeroUI.length() - 1);
    if (numeroUI == "" || numeroUI == "-") numeroUI = "0";
    empezarUI = false;
    actualizarEntrada();
  } else if (tecla == 's') {
    if (empezarUI && pendienteUI) numeroUI = "0";
    if (numeroUI.startsWith("-")) numeroUI.remove(0, 1);
    else numeroUI = "-" + numeroUI;
    empezarUI = false;
    actualizarEntrada();
  } else if (tecla == 'r') {
    if (evaluarUI("sqrt(" + numeroUI + ")")) empezarUI = pendienteUI == 0;
  } else if (tecla == '=' || strchr("+-*/", tecla)) {
    if (pendienteUI && !empezarUI) {
      String expresion = formato(memoriaUI, 17) + " " + pendienteUI + " " + numeroUI;
      if (!evaluarUI(expresion)) return;
    } else if (tecla == '=' && pendienteUI) return;
    if (tecla == '=') {
      if (!pendienteUI) pantalla(numeroUI, "= " + formatoPantalla(strtod(numeroUI.c_str(), nullptr)));
      pendienteUI = 0;
    } else {
      memoriaUI = strtod(numeroUI.c_str(), nullptr);
      pendienteUI = tecla;
      actualizarEntrada();
    }
    empezarUI = true;
  }
}

// Matriz: filas de entrada con pull-up; cada columna se activa en bajo.
const uint8_t filasTeclado[] = {13, 14, 25, 26};
const uint8_t columnasTeclado[] = {16, 17, 18, 19};
const char mapaTeclado[4][4] = {
  {'7', '8', '9', '/'}, {'4', '5', '6', '*'},
  {'1', '2', '3', '-'}, {'.', '0', '=', '+'}
};
const uint8_t botones[] = {27, 32, 33, 23};
const char funciones[] = {'c', 'd', 's', 'r'};

char leerTeclado() {
  for (unsigned c = 0; c < 4; ++c) {
    pinMode(columnasTeclado[c], OUTPUT);
    digitalWrite(columnasTeclado[c], LOW);
    delayMicroseconds(100);
    char tecla = 0;
    for (unsigned f = 0; f < 4; ++f)
      if (digitalRead(filasTeclado[f]) == LOW) tecla = mapaTeclado[f][c];
    pinMode(columnasTeclado[c], INPUT); // Las otras columnas quedan en alta impedancia.
    if (tecla) return tecla;
  }
  for (unsigned b = 0; b < 4; ++b)
    if (digitalRead(botones[b]) == LOW) return funciones[b];
  return 0;
}

void procesarTeclado() {
  static char anterior = 0, estable = 0;
  static unsigned long cambio = 0;
  char tecla = leerTeclado();
  if (tecla != anterior) { anterior = tecla; cambio = millis(); }
  if (tecla != estable && millis() - cambio >= 25) {
    estable = tecla;
    if (tecla) {
      teclaUI(tecla);
      Serial.printf("TECLA %c | LCD [%s] [%s]\n", tecla, filaSuperior.c_str(), filaInferior.c_str());
    }
  }
}

void pruebasTeclado() {
  const struct { const char *teclas; const char *pantalla; } casosUI[] = {
    {"c12+8=", "= 20"}, {"c12.5+3.25=", "= 15.75"},
    {"c12-8=", "= 4"}, {"c2.5-7.75=", "= -5.25"},
    {"c6*7=", "= 42"}, {"c1.5*2.4=", "= 3.6"},
    {"c8/2=", "= 4"}, {"c7.5/2.5=", "= 3"},
    {"c81r", "= 9"}, {"c2.25r", "= 1.5"},
    {"c12d+3=", "= 4"}, {"c2s*3=", "= -6"},
    {"c1..5+1=", "= 2.5"}, {"c2+3=*4=", "= 20"},
    {"c9+4r=", "= 11"}, {"c2+s3=", "= -1"},
    {"c5/0=", "AC: reiniciar"}, {"c4sr", "AC: reiniciar"},
    {"c5/0=2+3=", "= 5"}, {"c2+*3=", "= 6"}
  };
  unsigned aprobadas = 0;
  for (const auto &caso : casosUI) {
    for (const char *p = caso.teclas; *p; ++p) teclaUI(*p);
    bool pasa = filaInferior == caso.pantalla;
    if (pasa) ++aprobadas;
    Serial.printf("%s TECLAS %s | LCD [%s] [%s]\n", pasa ? "PASS" : "FAIL",
                  caso.teclas, filaSuperior.c_str(), filaInferior.c_str());
  }
  Serial.printf("PRUEBAS TECLADO: %u/20 aprobadas\n", aprobadas);
  limpiarUI();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  ayuda();
  Serial.println("LISTA. Escribe una operacion:");
  for (uint8_t pin : filasTeclado) pinMode(pin, INPUT_PULLUP);
  for (uint8_t pin : columnasTeclado) pinMode(pin, INPUT);
  for (uint8_t pin : botones) pinMode(pin, INPUT_PULLUP);
  Wire.begin(21, 22);
  Wire.setClock(100000);
  delay(50);
  lcdNibble(0x30); delay(5); lcdNibble(0x30); delay(5); lcdNibble(0x30);
  lcdNibble(0x20); lcdByte(0x28); lcdByte(0x0c); lcdByte(0x06); lcdByte(0x01);
  delay(3);
  limpiarUI();
  Serial.println("TECLADO LISTO: AC, DEL, +/-, RAIZ y matriz numerica.");
}

void loop() {
  procesarTeclado();
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (demasiadoLarga) Serial.println("ERROR: linea demasiado larga (maximo 127).");
      else if (longitud) {
        linea[longitud] = '\0';
        Serial.printf("> %s\n", linea);
        if (strcmp(linea, "ayuda") == 0) ayuda();
        else if (strcmp(linea, "pruebas") == 0) pruebas();
        else if (strcmp(linea, "pruebasteclado") == 0) pruebasTeclado();
        else {
          double resultado = 0;
          Estado estado = calcular(linea, resultado);
          if (estado == CALC_OK) Serial.printf("Resultado = %.12g\n", resultado);
          else Serial.printf("ERROR: %s\n", mensaje(estado));
        }
      }
      longitud = 0;
      demasiadoLarga = false;
    } else if (c == '\b' || c == 127) {
      if (longitud && !demasiadoLarga) --longitud;
    } else if (c >= 32 && !demasiadoLarga) {
      if (longitud < sizeof(linea) - 1) linea[longitud++] = c;
      else demasiadoLarga = true; // Descarta toda la linea para no ejecutar un fragmento.
    }
  }
  delay(1);
}
