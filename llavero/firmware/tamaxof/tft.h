// tft.h - Pantalla TFT de 2.01" (Estardyn, 240x296, controlador JD9853, SPI) para el llavero v2.
//
// Es un reemplazo DIRECTO de oled.h: la misma clase "Oled" con los mismos métodos (px, texto,
// barra, mostrar...). La interfaz de siempre se sigue dibujando en un lienzo de 128x64 y aquí
// se pinta al DOBLE (256x128) en horizontal, centrada en los 296x240 y a color. Así el llavero
// funciona con la pantalla nueva desde el primer día; la interfaz a color "de verdad" viene después.
//
// Conexión (propuesta de proyectos/tamaxof-llavero.md):
//   SCL->GPIO21  SDA->GPIO20  RES->GPIO10  DC->GPIO9  CS->GPIO8  BL->GPIO7 (directo: el módulo trae su transistor)
//   Botones 1/2/3, vibración 5 y pila 0 no cambian (0..5 son los únicos que despiertan a la C3).
//   VCC->3V3  GND->GND
// Secuencia de arranque del JD9853: la de LovyanGFX (Panel_JD9853, licencia FreeBSD).
// La memoria del JD9853 es de 240x320; el panel muestra 296 filas. Si la imagen sale corrida,
// ajusta TFT_OFS (0..24) hasta que quede centrada.
#pragma once
#include <Arduino.h>
#include <SPI.h>

#ifndef TFT_SCK   // pines de la PCB v2 (pcb_v2/): la tira de la pantalla cae derecho sobre la C3
#define TFT_SCK 21
#define TFT_MOSI 20
#define TFT_RST 10
#define TFT_DC 9
#define TFT_CS 8
#define TFT_BL 7
#endif
#ifndef TFT_OFS
#define TFT_OFS 12            // filas sin usar antes del panel (memoria 320, panel 296)
#endif
#ifndef TFT_VERTICAL
#define TFT_VERTICAL 1         // 1 = vertical (240x296, forma Tamagotchi); 0 = horizontal (296x240)
#endif
#if TFT_VERTICAL
#define TFT_ANCHO 240
#define TFT_ALTO 296
#define BANDA_Y 104            // la interfaz de siempre (128x64) va aquí, a 240x120
#else
#define TFT_ANCHO 296
#define TFT_ALTO 240
#endif

// misma fuente 5x7 de oled.h
static const uint8_t FUENTE[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x5F,0x00,0x00, 0x00,0x07,0x00,0x07,0x00, 0x14,0x7F,0x14,0x7F,0x14,
  0x24,0x2A,0x7F,0x2A,0x12, 0x23,0x13,0x08,0x64,0x62, 0x36,0x49,0x56,0x20,0x50, 0x00,0x08,0x07,0x03,0x00,
  0x00,0x1C,0x22,0x41,0x00, 0x00,0x41,0x22,0x1C,0x00, 0x2A,0x1C,0x7F,0x1C,0x2A, 0x08,0x08,0x3E,0x08,0x08,
  0x00,0x80,0x70,0x30,0x00, 0x08,0x08,0x08,0x08,0x08, 0x00,0x00,0x60,0x60,0x00, 0x20,0x10,0x08,0x04,0x02,
  0x3E,0x51,0x49,0x45,0x3E, 0x00,0x42,0x7F,0x40,0x00, 0x72,0x49,0x49,0x49,0x46, 0x21,0x41,0x49,0x4D,0x33,
  0x18,0x14,0x12,0x7F,0x10, 0x27,0x45,0x45,0x45,0x39, 0x3C,0x4A,0x49,0x49,0x31, 0x41,0x21,0x11,0x09,0x07,
  0x36,0x49,0x49,0x49,0x36, 0x46,0x49,0x49,0x29,0x1E, 0x00,0x00,0x14,0x00,0x00, 0x00,0x40,0x34,0x00,0x00,
  0x00,0x08,0x14,0x22,0x41, 0x14,0x14,0x14,0x14,0x14, 0x00,0x41,0x22,0x14,0x08, 0x02,0x01,0x59,0x09,0x06,
  0x3E,0x41,0x5D,0x59,0x4E, 0x7C,0x12,0x11,0x12,0x7C, 0x7F,0x49,0x49,0x49,0x36, 0x3E,0x41,0x41,0x41,0x22,
  0x7F,0x41,0x41,0x41,0x3E, 0x7F,0x49,0x49,0x49,0x41, 0x7F,0x09,0x09,0x09,0x01, 0x3E,0x41,0x41,0x51,0x73,
  0x7F,0x08,0x08,0x08,0x7F, 0x00,0x41,0x7F,0x41,0x00, 0x20,0x40,0x41,0x3F,0x01, 0x7F,0x08,0x14,0x22,0x41,
  0x7F,0x40,0x40,0x40,0x40, 0x7F,0x02,0x1C,0x02,0x7F, 0x7F,0x04,0x08,0x10,0x7F, 0x3E,0x41,0x41,0x41,0x3E,
  0x7F,0x09,0x09,0x09,0x06, 0x3E,0x41,0x51,0x21,0x5E, 0x7F,0x09,0x19,0x29,0x46, 0x26,0x49,0x49,0x49,0x32,
  0x03,0x01,0x7F,0x01,0x03, 0x3F,0x40,0x40,0x40,0x3F, 0x1F,0x20,0x40,0x20,0x1F, 0x3F,0x40,0x38,0x40,0x3F,
  0x63,0x14,0x08,0x14,0x63, 0x03,0x04,0x78,0x04,0x03, 0x61,0x59,0x49,0x4D,0x43, 0x00,0x7F,0x41,0x41,0x41,
  0x02,0x04,0x08,0x10,0x20, 0x00,0x41,0x41,0x41,0x7F, 0x04,0x02,0x01,0x02,0x04, 0x40,0x40,0x40,0x40,0x40,
  0x00,0x03,0x07,0x08,0x00, 0x20,0x54,0x54,0x78,0x40, 0x7F,0x28,0x44,0x44,0x38, 0x38,0x44,0x44,0x44,0x28,
  0x38,0x44,0x44,0x28,0x7F, 0x38,0x54,0x54,0x54,0x18, 0x00,0x08,0x7E,0x09,0x02, 0x18,0xA4,0xA4,0x9C,0x78,
  0x7F,0x08,0x04,0x04,0x78, 0x00,0x44,0x7D,0x40,0x00, 0x20,0x40,0x40,0x3D,0x00, 0x7F,0x10,0x28,0x44,0x00,
  0x00,0x41,0x7F,0x40,0x00, 0x7C,0x04,0x78,0x04,0x78, 0x7C,0x08,0x04,0x04,0x78, 0x38,0x44,0x44,0x44,0x38,
  0xFC,0x18,0x24,0x24,0x18, 0x18,0x24,0x24,0x18,0xFC, 0x7C,0x08,0x04,0x04,0x08, 0x48,0x54,0x54,0x54,0x24,
  0x04,0x04,0x3F,0x44,0x24, 0x3C,0x40,0x40,0x20,0x7C, 0x1C,0x20,0x40,0x20,0x1C, 0x3C,0x40,0x30,0x40,0x3C,
  0x44,0x28,0x10,0x28,0x44, 0x4C,0x90,0x90,0x90,0x7C, 0x44,0x64,0x54,0x4C,0x44, 0x00,0x08,0x36,0x41,0x00,
  0x00,0x00,0x77,0x00,0x00, 0x00,0x41,0x36,0x08,0x00, 0x02,0x01,0x02,0x04,0x02,
};

class Oled {
 public:
  static const int W = 128, H = 64;
  static const int CW = W / 8, CH = H / 8;      // celdas de color de 8x8 (16 x 8)
  uint8_t buf[W * H / 8];
  uint16_t frente = 0xFFFF, fondo = 0x0000;     // RGB565
  // Color de cada celda de 8x8: "tinta" para lo prendido y "papel" para lo apagado.
  // Así las pantallas de siempre (dibujadas en 1 bit) salen a color pintando zonas después de dibujar.
  uint16_t tinta_[CW * CH], papel_[CW * CH];

  void tinta(int x, int y, int w, int h, uint16_t c) { zona(tinta_, x, y, w, h, c); }
  void papel(int x, int y, int w, int h, uint16_t c) { zona(papel_, x, y, w, h, c); }

  bool begin(uint8_t = 0) {
    pinMode(TFT_CS, OUTPUT); digitalWrite(TFT_CS, HIGH);
    pinMode(TFT_DC, OUTPUT);
    pinMode(TFT_RST, OUTPUT);
    ledcAttach(TFT_BL, 5000, 8);
    ledcWrite(TFT_BL, 0);
    SPI.begin(TFT_SCK, -1, TFT_MOSI, TFT_CS);
    digitalWrite(TFT_RST, HIGH); delay(5);
    digitalWrite(TFT_RST, LOW); delay(10);
    digitalWrite(TFT_RST, HIGH); delay(120);
    static const uint8_t INIT[] = {
        0x01, 0x80, 20,
        0xDF, 2, 0x98, 0x53,
        0xDE, 1, 0x00,
        0xB2, 1, 0x38,
        0xB7, 4, 0x00, 0x29, 0x00, 0x51,
        0xBB, 6, 0x28, 0x2F, 0x55, 0x73, 0x63, 0xF0,
        0xC0, 2, 0x22, 0xA2,
        0xC1, 1, 0x12,
        0xC3, 8, 0x7D, 0x08, 0x08, 0x0C, 0xC2, 0x72, 0x22, 0x88,
        0xC4, 12, 0x00, 0x00, 0xA0, 0x79, 0x0A, 0x0B, 0x16, 0x79, 0x0A, 0x0B, 0x16, 0x82,
        0xC8, 32, 0x3F, 0x29, 0x23, 0x20, 0x27, 0x2D, 0x2A, 0x2B, 0x2A, 0x28, 0x25, 0x17, 0x12, 0x0D, 0x07, 0x02,
                  0x3F, 0x29, 0x23, 0x20, 0x27, 0x2D, 0x2A, 0x2B, 0x2A, 0x28, 0x25, 0x17, 0x12, 0x0D, 0x07, 0x02,
        0xD0, 5, 0x04, 0x04, 0x6A, 0x1C, 0x03,
        0xD7, 2, 0x00, 0x20,
        0xE6, 1, 0x10,
        0xDE, 1, 0x01,
        0xBB, 1, 0x04,
        0xD7, 1, 0x12,
        0xB7, 5, 0x03, 0x13, 0xE5, 0x38, 0x38,
        0xC1, 3, 0x14, 0x15, 0xC0,
        0xC2, 2, 0x06, 0x3A,
        0xC4, 2, 0x72, 0x12,
        0xBE, 1, 0x00,
        0xDE, 1, 0x00,
        0x35, 1, 0x00,
        0x36, 1, TFT_VERTICAL ? 0x00 : 0x60,   // vertical normal u horizontal (MV + MX)
        0x3A, 1, 0x05,          // 16 bits por pixel
        0x11, 0x80, 120,
        0x29, 0x80, 10,
        0x00};
    for (const uint8_t* p = INIT; *p;) {
      uint8_t c = *p++, n = *p++;
      bool espera = n & 0x80;
      n &= 0x7F;
      comando(c, p, n);
      p += n;
      if (espera) delay(*p++);
    }
    borrarTodo();
    limpiar();
    mostrar();
    brillo(0xCF);
    return true;
  }

  // ---------- colores ----------
  static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
  void colores(uint16_t f, uint16_t b) { frente = f; fondo = b; }

  // ---------- igual que oled.h ----------
  void brillo(uint8_t b) { _brillo = b; ledcWrite(TFT_BL, b); }
  void dormir() { ledcWrite(TFT_BL, 0); comando(0x28, nullptr, 0); comando(0x10, nullptr, 0); }
  void despertar() { comando(0x11, nullptr, 0); delay(5); comando(0x29, nullptr, 0); ledcWrite(TFT_BL, _brillo); }

#if TFT_VERTICAL
  // Vertical: el lienzo 128x64 se pinta a 240x120 (escala 15/8) en la franja de en medio.
  // Arriba y abajo quedan libres para encabezado() y pie() a color.
  void mostrar() {
    static uint8_t antes[W * H / 8];
    static uint16_t tAntes[CW * CH], pAntes[CW * CH];
    static bool primera = true;
    uint16_t linea[TFT_ANCHO];
    for (int pag = 0; pag < H / 8; pag++) {
      bool igual = !primera && !memcmp(&antes[pag * W], &buf[pag * W], W) &&
                   !memcmp(&tAntes[pag * CW], &tinta_[pag * CW], CW * 2) && !memcmp(&pAntes[pag * CW], &papel_[pag * CW], CW * 2);
      if (igual) continue;
      memcpy(&antes[pag * W], &buf[pag * W], W);
      memcpy(&tAntes[pag * CW], &tinta_[pag * CW], CW * 2);
      memcpy(&pAntes[pag * CW], &papel_[pag * CW], CW * 2);
      ventana(0, BANDA_Y + pag * 15, TFT_ANCHO, 15);
      SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
      digitalWrite(TFT_DC, HIGH);
      digitalWrite(TFT_CS, LOW);
      for (int dy = 0; dy < 15; dy++) {
        int b = dy * 8 / 15;                     // renglón del lienzo dentro de la página
        for (int x = 0; x < TFT_ANCHO; x++) {
          int cx = x * 8 / 15, cel = pag * CW + (cx >> 3);
          uint16_t c = (buf[pag * W + cx] >> b) & 1 ? tinta_[cel] : papel_[cel];
          linea[x] = (c >> 8) | (c << 8);
        }
        SPI.writeBytes((uint8_t*)linea, sizeof linea);
      }
      digitalWrite(TFT_CS, HIGH);
      SPI.endTransaction();
    }
    primera = false;
  }

  // Texto a color directo en la pantalla (fuera del lienzo). x = -1 lo centra.
  void textoColor(int x, int y, const char* s, uint8_t esc, uint16_t color, uint16_t fondoTxt) {
    int n = strlen(s), w = n * 6 * esc;
    if (x < 0) x = (TFT_ANCHO - w) / 2;
    uint16_t c1 = (color >> 8) | (color << 8), c0 = (fondoTxt >> 8) | (fondoTxt << 8);
    uint16_t fila[TFT_ANCHO];
    if (w > TFT_ANCHO) w = TFT_ANCHO;
    ventana(x, y, w, 8 * esc);
    SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
    digitalWrite(TFT_DC, HIGH);
    digitalWrite(TFT_CS, LOW);
    for (int ry = 0; ry < 8 * esc; ry++) {
      int bit = ry / esc;
      for (int px_ = 0; px_ < w; px_++) {
        int ci = px_ / (6 * esc), col = (px_ % (6 * esc)) / esc;
        char ch = s[ci];
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        bool on = col < 5 && (pgm_read_byte(FUENTE + (ch - 0x20) * 5 + col) >> bit) & 1;
        fila[px_] = on ? c1 : c0;
      }
      SPI.writeBytes((uint8_t*)fila, w * 2);
    }
    digitalWrite(TFT_CS, HIGH);
    SPI.endTransaction();
  }

  void franja(int y, int h, uint16_t color) {
    uint16_t c = (color >> 8) | (color << 8), fila[TFT_ANCHO];
    for (int i = 0; i < TFT_ANCHO; i++) fila[i] = c;
    ventana(0, y, TFT_ANCHO, h);
    SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
    digitalWrite(TFT_DC, HIGH);
    digitalWrite(TFT_CS, LOW);
    for (int i = 0; i < h; i++) SPI.writeBytes((uint8_t*)fila, sizeof fila);
    digitalWrite(TFT_CS, HIGH);
    SPI.endTransaction();
  }

  // Encabezado: hora grande y la pila del llavero. Solo repinta si cambió.
  void encabezado(const char* hora, int pila) {
    static char hAntes[8] = "";
    static int pAntes = -2;
    if (!strcmp(hora, hAntes) && pila == pAntes) return;
    strlcpy(hAntes, hora, sizeof hAntes);
    pAntes = pila;
    const uint16_t AZUL = rgb(16, 24, 48), NAR = rgb(255, 140, 0);
    franja(0, BANDA_Y - 4, AZUL);
    textoColor(-1, 14, hora, 7, rgb(255, 255, 255), AZUL);
    char t[16];
    snprintf(t, sizeof t, "PILA %d%%", pila);
    textoColor(-1, 78, t, 2, pila < 20 ? rgb(255, 60, 60) : NAR, AZUL);
  }

  // Pie: estado de la moto (texto corto y su color).
  void pie(const char* txt, uint16_t color) {
    static char antes[24] = "";
    static uint16_t cAntes = 0;
    if (!strcmp(txt, antes) && color == cAntes) return;
    strlcpy(antes, txt, sizeof antes);
    cAntes = color;
    const uint16_t FONDO = rgb(16, 24, 48);
    int y = BANDA_Y + 124;
    franja(y, TFT_ALTO - y, FONDO);
    textoColor(-1, y + 22, txt, 3, color, FONDO);
  }
#else
  // Pinta el lienzo 128x64 al doble (256x128), centrado. Solo manda lo que cambió (por renglones).
  void mostrar() {
    const int x0 = (TFT_ANCHO - W * 2) / 2, y0 = (TFT_ALTO - H * 2) / 2;
    static uint8_t antes[W * H / 8];
    static uint16_t tAntes[CW * CH], pAntes[CW * CH];
    static bool primera = true;
    uint16_t linea[W * 2];
    for (int pag = 0; pag < H / 8; pag++) {
      bool igual = !primera && !memcmp(&antes[pag * W], &buf[pag * W], W) &&
                   !memcmp(&tAntes[pag * CW], &tinta_[pag * CW], CW * 2) && !memcmp(&pAntes[pag * CW], &papel_[pag * CW], CW * 2);
      if (igual) continue;   // este bloque de 8 renglones no cambió
      memcpy(&antes[pag * W], &buf[pag * W], W);
      memcpy(&tAntes[pag * CW], &tinta_[pag * CW], CW * 2);
      memcpy(&pAntes[pag * CW], &papel_[pag * CW], CW * 2);
      ventana(x0, y0 + pag * 16, W * 2, 16);
      SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
      digitalWrite(TFT_DC, HIGH);
      digitalWrite(TFT_CS, LOW);
      for (int b = 0; b < 8; b++) {
        for (int x = 0; x < W; x++) {
          int cel = pag * CW + (x >> 3);
          uint16_t c = (buf[pag * W + x] >> b) & 1 ? tinta_[cel] : papel_[cel];
          c = (c >> 8) | (c << 8);
          linea[2 * x] = linea[2 * x + 1] = c;
        }
        SPI.writeBytes((uint8_t*)linea, sizeof linea);   // cada renglón va dos veces (doble alto)
        SPI.writeBytes((uint8_t*)linea, sizeof linea);
      }
      digitalWrite(TFT_CS, HIGH);
      SPI.endTransaction();
    }
    primera = false;
  }

  void encabezado(const char*, int) {}
  void pie(const char*, uint16_t) {}
#endif

  void limpiar() {
    memset(buf, 0, sizeof buf);
    for (int i = 0; i < CW * CH; i++) { tinta_[i] = frente; papel_[i] = fondo; }
  }
  void px(int x, int y, bool on = true) {
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    if (on) buf[x + (y / 8) * W] |= 1 << (y & 7); else buf[x + (y / 8) * W] &= ~(1 << (y & 7));
  }
  void rellenar(int x, int y, int w, int h, bool on = true) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) px(i, j, on); }
  void marco(int x, int y, int w, int h, bool on = true) {
    for (int i = x; i < x + w; i++) { px(i, y, on); px(i, y + h - 1, on); }
    for (int j = y; j < y + h; j++) { px(x, j, on); px(x + w - 1, j, on); }
  }
  void linea(int x0, int y0, int x1, int y1, bool on = true) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
      px(x0, y0, on);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * e;
      if (e2 >= dy) { e += dy; x0 += sx; }
      if (e2 <= dx) { e += dx; y0 += sy; }
    }
  }
  void circulo(int cx, int cy, int r, bool lleno = true, bool on = true) {
    for (int y = -r; y <= r; y++)
      for (int x = -r; x <= r; x++) {
        int d = x * x + y * y;
        if (lleno ? d <= r * r : (d <= r * r && d > (r - 1) * (r - 1))) px(cx + x, cy + y, on);
      }
  }
  void redondo(int x, int y, int w, int h, int r, bool on = true) {
    rellenar(x + r, y, w - 2 * r, h, on);
    rellenar(x, y + r, w, h - 2 * r, on);
    circulo(x + r, y + r, r, true, on); circulo(x + w - r - 1, y + r, r, true, on);
    circulo(x + r, y + h - r - 1, r, true, on); circulo(x + w - r - 1, y + h - r - 1, r, true, on);
  }
  void triangulo(int x0, int y0, int x1, int y1, int x2, int y2, bool on = true) {
    int minx = min(x0, min(x1, x2)), maxx = max(x0, max(x1, x2)), miny = min(y0, min(y1, y2)), maxy = max(y0, max(y1, y2));
    for (int y = miny; y <= maxy; y++)
      for (int x = minx; x <= maxx; x++) {
        int a = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0), b = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1),
            c = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
        if ((a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0)) px(x, y, on);
      }
  }
  int letra(int x, int y, char c, uint8_t esc = 1, bool on = true) {
    if (c < 0x20 || c > 0x7E) c = '?';
    const uint8_t* g = FUENTE + (c - 0x20) * 5;
    for (int i = 0; i < 5; i++) {
      uint8_t col = pgm_read_byte(g + i);
      for (int j = 0; j < 8; j++)
        if (col & (1 << j)) rellenar(x + i * esc, y + j * esc, esc, esc, on);
    }
    return 6 * esc;
  }
  int texto(int x, int y, const char* s, uint8_t esc = 1, bool on = true) {
    while (*s) x += letra(x, y, *s++, esc, on);
    return x;
  }
  static int ancho(const char* s, uint8_t esc = 1) { return strlen(s) * 6 * esc - esc; }
  void centrado(int y, const char* s, uint8_t esc = 1, bool on = true) { texto((W - ancho(s, esc)) / 2, y, s, esc, on); }
  void barra(int x, int y, int w, int h, float v) {
    marco(x, y, w, h);
    int l = (int)((w - 2) * constrain(v, 0.0f, 1.0f));
    rellenar(x + 1, y + 1, l, h - 2);
  }

 private:
  uint8_t _brillo = 0xCF;

  // pinta las celdas de 8x8 que toca el rectángulo (en coordenadas del lienzo 128x64)
  void zona(uint16_t* m, int x, int y, int w, int h, uint16_t c) {
    if (w <= 0 || h <= 0) return;
    int c0 = max(0, x >> 3), c1 = min(CW - 1, (x + w - 1) >> 3);
    int f0 = max(0, y >> 3), f1 = min(CH - 1, (y + h - 1) >> 3);
    for (int f = f0; f <= f1; f++)
      for (int k = c0; k <= c1; k++) m[f * CW + k] = c;
  }

  void comando(uint8_t c, const uint8_t* d, uint8_t n) {
    SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
    digitalWrite(TFT_CS, LOW);
    digitalWrite(TFT_DC, LOW);
    SPI.write(c);
    if (n) { digitalWrite(TFT_DC, HIGH); SPI.writeBytes(d, n); }
    digitalWrite(TFT_CS, HIGH);
    SPI.endTransaction();
  }
  void ventana(int x, int y, int w, int h) {
    // en horizontal (MV) las columnas son la dimensión de 320: ahí va el desfase
#if TFT_VERTICAL
    uint16_t xa = x, xb = x + w - 1, ya = y + TFT_OFS, yb = ya + h - 1;     // vertical: el desfase va en las filas
#else
    uint16_t xa = x + TFT_OFS, xb = xa + w - 1, ya = y, yb = y + h - 1;
#endif
    uint8_t cx[4] = {(uint8_t)(xa >> 8), (uint8_t)xa, (uint8_t)(xb >> 8), (uint8_t)xb};
    uint8_t cy[4] = {(uint8_t)(ya >> 8), (uint8_t)ya, (uint8_t)(yb >> 8), (uint8_t)yb};
    comando(0x2A, cx, 4);
    comando(0x2B, cy, 4);
    comando(0x2C, nullptr, 0);
  }
  void borrarTodo() {   // toda la memoria (320x240) en negro
    uint16_t xa = 0, xb = 319;
#if TFT_VERTICAL
    uint8_t cx[4] = {0, 0, 0, 239}, cy[4] = {0, 0, (uint8_t)(xb >> 8), (uint8_t)xb};
#else
    uint8_t cx[4] = {0, 0, (uint8_t)(xb >> 8), (uint8_t)xb}, cy[4] = {0, 0, 0, 239};
#endif
    (void)xa;
    comando(0x2A, cx, 4);
    comando(0x2B, cy, 4);
    comando(0x2C, nullptr, 0);
    static uint8_t cero[640] = {0};
    SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
    digitalWrite(TFT_DC, HIGH);
    digitalWrite(TFT_CS, LOW);
    for (int i = 0; i < 240; i++) SPI.writeBytes(cero, sizeof cero);   // 240 x 640 bytes = 240x320 pixeles
    digitalWrite(TFT_CS, HIGH);
    SPI.endTransaction();
  }
};
