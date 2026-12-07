/*
 * st7735.h — универсальный драйвер ST7735R/S, 160x128 (1.77"), RGB565
 * Платформы: Arduino IDE (AVR/ESP/STM32duino) и «голый» STM32 (HAL)
 *
 * ЗАНЯТЫЕ ПИНЫ Arduino Uno/Nano/Pro Mini (ATmega328):
 *   11 MOSI ──┬── TFT SDA / MOSI / DIN
 *   13 SCK  ──┴── TFT SCK / CLK
 *   12 MISO ──── TFT MISO (если есть)
 *   10 TFT_CS (также SS AVR: держать OUTPUT!)
 *    9 TFT_DC
 *    8 TFT_RST
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "color565.h"

/* псевдонимы для примеров */
#ifndef ST7735_BLACK
#define ST7735_BLACK    COLOR565_BLACK
#define ST7735_WHITE    COLOR565_WHITE
#define ST7735_RED      COLOR565_RED
#define ST7735_GREEN    COLOR565_LIME
#define ST7735_BLUE     COLOR565_BLUE
#define ST7735_CYAN     COLOR565_CYAN
#define ST7735_MAGENTA  COLOR565_MAGENTA
#define ST7735_YELLOW   COLOR565_YELLOW
#define ST7735_ORANGE   COLOR565_ORANGE
#define ST7735_DIM_GRAY COLOR565_DIM_GRAY
#endif

/* ---------- команды контроллера ---------- */
#define ST7735_NOP      0x00
#define ST7735_SWRESET  0x01
#define ST7735_SLPIN    0x10
#define ST7735_SLPOUT   0x11
#define ST7735_NORON    0x13
#define ST7735_INVOFF   0x20
#define ST7735_INVON    0x21
#define ST7735_DISPOFF  0x28
#define ST7735_DISPON   0x29
#define ST7735_CASET    0x2A
#define ST7735_RASET    0x2B
#define ST7735_RAMWR    0x2C
#define ST7735_MADCTL   0x36
#define ST7735_COLMOD   0x3A
#define ST7735_FRMCTR1  0xB1
#define ST7735_FRMCTR2  0xB2
#define ST7735_FRMCTR3  0xB3
#define ST7735_INVCTR   0xB4
#define ST7735_PWCTR1   0xC0
#define ST7735_PWCTR2   0xC1
#define ST7735_PWCTR3   0xC2
#define ST7735_PWCTR4   0xC3
#define ST7735_PWCTR5   0xC4
#define ST7735_VMCTR1   0xC5
#define ST7735_GMCTRP1  0xE0
#define ST7735_GMCTRN1  0xE1
#define ST7735_VSCRDEF  0x33
#define ST7735_VSCSAD   0x37

/* ---------- биты MADCTL ---------- */
#define ST7735_MADCTL_MY  0x80
#define ST7735_MADCTL_MX  0x40
#define ST7735_MADCTL_MV  0x20
#define ST7735_MADCTL_RGB 0x00
#define ST7735_MADCTL_BGR 0x08
#ifndef ST7735_MADCTL_COLOR
#define ST7735_MADCTL_COLOR  ST7735_MADCTL_RGB
#endif

/* ---------- настройки ---------- */
#ifndef ST7735_TEXT_MAX_PX
#define ST7735_TEXT_MAX_PX  28
#endif
#ifndef ST7735_TEXT_MAX_H
#define ST7735_TEXT_MAX_H   16
#endif
#ifndef ST7735_TERM_ROWS
#define ST7735_TERM_ROWS    16
#endif
#ifndef ST7735_TERM_COLS
#define ST7735_TERM_COLS    27
#endif
#ifndef ST7735_ENABLE_TERMINAL
#define ST7735_ENABLE_TERMINAL  0
#endif
#ifndef ST7735_ENABLE_PRINTF
#define ST7735_ENABLE_PRINTF  0
#endif
#ifndef ST7735_ENABLE_ARC
#define ST7735_ENABLE_ARC  0
#endif
#ifndef ST7735_CHUNK
#if defined(__AVR__)
#define ST7735_CHUNK  64
#else
#define ST7735_CHUNK  256
#endif
#endif

/* ---------- вариант платы ---------- */
enum ST7735Tab {
    ST7735R_RED    = 0,
    ST7735R_GREEN  = 1,
    ST7735R_GREEN3 = 2,
    ST7735R_BLACK  = 3
};

enum ST7735Align {
    ST7735_ALIGN_LEFT = 0,
    ST7735_ALIGN_CENTER,
    ST7735_ALIGN_RIGHT
};

inline uint16_t RGB565(uint8_t R, uint8_t G, uint8_t B) {
    return ((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3);
}

/* NaN/±Inf проверка. __builtin_isfinite — GCC/Clang встроенная,
 * не тянет libm, ~10 тактов на AVR (проверка экспоненты).
 * Альтернатива (v==v)&&((v-v)==0) ломается с -ffast-math и медленнее (~50-100 тактов). */
inline bool st7735_isfinite(double v) {
    return __builtin_isfinite(v);
}
inline bool st7735_range_ok(double minVal, double maxVal) {
    return st7735_isfinite(minVal) && st7735_isfinite(maxVal) && (minVal < maxVal);
}

/* ---------- форматер double без зависимостей ---------- */
/* Быстрая запись "OVF" с проверкой размера. Возвращает 3 или 0. */
static inline size_t st7735_ovf(char *buf, size_t n) {
    if (n < 4) return 0;
    buf[0] = 'O'; buf[1] = 'V'; buf[2] = 'F'; buf[3] = 0;
    return 3;
}

inline size_t st7735_fmtDouble(double d, uint8_t digits, char *buf, size_t n) {
    if (!buf || !n) return 0;
    buf[0] = 0;
    if (digits > 6) digits = 6;

    if (!st7735_isfinite(d)) return st7735_ovf(buf, n);

    /* Сохраняем исходный 32-битный диапазон. Запас 255 нужен на AVR,
       где double имеет точность float, и исключает переполнение при cast. */
    const double maxSafe = 4294967040.0;
    const bool negative = (d < 0.0);
    if (negative) d = -d;
    if (d > maxSafe) return st7735_ovf(buf, n);

    double round = 0.5;
    for (uint8_t k = 0; k < digits; ++k) round /= 10.0;
    d += round;
    if (d > maxSafe) return st7735_ovf(buf, n);

    const unsigned long whole = (unsigned long)d;
    unsigned long ip = whole;
    char tb[10];
    uint8_t t = 0;
    do {
        tb[t++] = (char)('0' + ip % 10UL);
        ip /= 10UL;
    } while (ip);

    const size_t need = (negative ? 1U : 0U) + t +
                        (digits ? (size_t)digits + 1U : 0U) + 1U;
    if (n < need) return 0;

    size_t i = 0;
    if (negative) buf[i++] = '-';
    while (t) buf[i++] = tb[--t];

    if (digits) {
        buf[i++] = '.';
        double rem = d - (double)whole;
        for (uint8_t k = 0; k < digits; ++k) {
            rem *= 10.0;
            /* 1e-5f (не 1e-9!): на AVR ULP(rem*10) >= 5.96e-8, поэтому
             * 1e-9 ИНЕРТЕН (тот же float), а 1e-5 активен и корректно
             * «выталкивает» разряд к идеальному HALF-AWAY-FROM-ZERO
             * (0.125@2 → "0.13", а не "0.12"). */
            uint8_t dg = (uint8_t)(rem + 1e-5f);
            if (dg > 9) dg = 9;
            buf[i++] = (char)('0' + dg);
            rem -= dg;
            if (rem < 0.0) rem = 0.0;
        }
    }
    buf[i] = 0;
    return i;
}

/* ---------- дескриптор шрифта ---------- */
typedef struct st7735_font_t {
    const uint8_t *data;
    uint8_t  w, h, bpc, flags;
    uint16_t first, count, first2, count2;
} st7735_font_t;

extern const st7735_font_t font5x7;
extern const st7735_font_t font7x11;

/* =====================================================================
   ПЛАТФОРМЕННЫЙ СЛОЙ
   ===================================================================== */
#if defined(ARDUINO) && !defined(ST7735_BARE_STM32)
  #define ST7735_PLAT_ARDUINO  1
#else
  #define ST7735_PLAT_STM32HAL 1
#endif

#if defined(ST7735_PLAT_ARDUINO)
  #include <Arduino.h>
  #if !defined(__AVR__)
  #include <SPI.h>
  #endif
  #define ST7735_DELAY_MS(ms)  delay(ms)
  void st7735_spi_write(const uint8_t *data, uint32_t len);
#else
  #include "main.h"
  #ifndef ST7735_SPI_HANDLE
    extern "C" { extern SPI_HandleTypeDef hspi1; }
    #define ST7735_SPI_HANDLE (&hspi1)
  #endif
  #ifndef ST7735_CS_GPIO
    #define ST7735_CS_GPIO   GPIOA
    #define ST7735_CS_PIN    GPIO_PIN_3
  #endif
  #ifndef ST7735_DC_GPIO
    #define ST7735_DC_GPIO   GPIOA
    #define ST7735_DC_PIN    GPIO_PIN_4
  #endif
  #ifndef ST7735_RST_GPIO
    #define ST7735_RST_GPIO  GPIOA
    #define ST7735_RST_PIN   GPIO_PIN_2
  #endif
  #define ST7735_CS_LOW()   HAL_GPIO_WritePin(ST7735_CS_GPIO,  ST7735_CS_PIN,  GPIO_PIN_RESET)
  #define ST7735_CS_HIGH()  HAL_GPIO_WritePin(ST7735_CS_GPIO,  ST7735_CS_PIN,  GPIO_PIN_SET)
  #define ST7735_DC_LOW()   HAL_GPIO_WritePin(ST7735_DC_GPIO,  ST7735_DC_PIN,  GPIO_PIN_RESET)
  #define ST7735_DC_HIGH()  HAL_GPIO_WritePin(ST7735_DC_GPIO,  ST7735_DC_PIN,  GPIO_PIN_SET)
  #define ST7735_RST_LOW()  HAL_GPIO_WritePin(ST7735_RST_GPIO, ST7735_RST_PIN, GPIO_PIN_RESET)
  #define ST7735_RST_HIGH() HAL_GPIO_WritePin(ST7735_RST_GPIO, ST7735_RST_PIN, GPIO_PIN_SET)
  #define ST7735_DELAY_MS(ms)  HAL_Delay(ms)
  static inline void st7735_spi_write(const uint8_t *data, uint32_t len) {
      HAL_SPI_Transmit(ST7735_SPI_HANDLE, (uint8_t *)data, (uint16_t)len, 100);
  }
#endif

/* =====================================================================
   КЛАСС
   ===================================================================== */
class ST7735 {
public:
    ST7735(int8_t cs = -1, int8_t dc = -1, int8_t rst = -1,
           uint8_t tab = ST7735R_BLACK);
    void begin(uint32_t spiHz = 8000000UL);

    void     setRotation(uint8_t r);
    uint8_t  getRotation(void) const { return _rotation; }
    int16_t  width(void)  const { return (int16_t)_width; }
    int16_t  height(void) const { return (int16_t)_height; }
    void     setOffsets(uint8_t colstart, uint8_t rowstart);

    void startWrite(void);
    void endWrite(void);

    void writeCommand(uint8_t c);
    void writeData8(uint8_t d);
    void writeData16(uint16_t d);
    void setAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
    void writePixels(const uint16_t *colors, uint32_t count);
    void writePixelsBytes(const uint8_t *bytes, uint32_t count);
    void writeColor(uint16_t color, uint32_t count);

    void drawPixel(int16_t x, int16_t y, uint16_t color);
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);
    void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color);
    void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color);
    void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
    void fillScreen(uint16_t color) { fillRect(0, 0, (int16_t)_width, (int16_t)_height, color); }
    void clear(uint16_t color = ST7735_BLACK);

    void drawEllipse(int16_t x0, int16_t y0, int16_t rx, int16_t ry, uint16_t color);
    void fillEllipse(int16_t x0, int16_t y0, int16_t rx, int16_t ry, uint16_t color);
    void drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color);
    void fillCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color);
    void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color);
    void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color);
    void drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                      int16_t x2, int16_t y2, uint16_t color);
    void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                      int16_t x2, int16_t y2, uint16_t color);
#if ST7735_ENABLE_ARC
    void fillArc(int16_t x0, int16_t y0, int16_t rOut, int16_t rIn,
                 int16_t startDeg, int16_t endDeg, uint16_t color);
#endif

    void drawProgressBar(int16_t x, int16_t y, int16_t w, int16_t h,
                         int32_t value, int32_t prev, int32_t vmax,
                         uint16_t fg, uint16_t bg, uint16_t border);
    void drawBitmapScaled(int16_t x, int16_t y, int16_t w, int16_t h,
                          const uint8_t *bmp, uint16_t fg, uint8_t scale,
                          bool invert = false);

    void drawImage(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px);
    void drawImageRAM(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px);
    void drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h,
                    const uint8_t *bitmap, uint16_t fg);
    void drawBitmapRAM(int16_t x, int16_t y, int16_t w, int16_t h,
                       const uint8_t *bitmap, uint16_t fg);
    void drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h,
                    const uint8_t *bitmap, uint16_t fg, uint16_t bg);
    void drawBitmapRAM(int16_t x, int16_t y, int16_t w, int16_t h,
                       const uint8_t *bitmap, uint16_t fg, uint16_t bg);

    void setScrollArea(int16_t topFixed, int16_t scrollHeight, int16_t botFixed);
    void scrollTo(int16_t offset);

    void invertDisplay(bool on);
    void setDisplayOn(bool on);
    void sleep(void);
    void wake(void);

    void setFont(const st7735_font_t *f);
    const st7735_font_t *font(void) const { return _font; }
    void setTextScale(uint8_t s);
    void setTextColor(uint16_t fg);
    void setTextColor(uint16_t fg, uint16_t bg);
    void setTextWrap(bool w) { _wrap = w; }
    void setCursor(int16_t x, int16_t y) { _cx = x; _cy = y; }
    int16_t cursorX(void) const { return _cx; }
    int16_t cursorY(void) const { return _cy; }

    void clearLine(int16_t x, int16_t y, int16_t w, uint8_t scale = 1) {
        fillRect(x, y, w, (int16_t)lineHeight(scale),
                 _textBgValid ? _textBg : ST7735_BLACK);
    }
    void clearLineBg(int16_t x, int16_t y, int16_t w, uint16_t bg, uint8_t scale = 1) {
        fillRect(x, y, w, (int16_t)lineHeight(scale), bg);
    }

    void print(const char *s);
    void print(char c) { char s[2] = { c, 0 }; print(s); }
    void print(int n)           { print((long)n); }
    void print(unsigned int n)  { print((unsigned long)n); }
    void print(long n);
    void print(unsigned long n);
    void print(double d, uint8_t digits = 2);
    void print(int n, uint8_t base)           { if (base == 10 || base == 0) print((long)n); else printBase((long)n, base); }
    void print(unsigned int n, uint8_t base)  { if (base == 10 || base == 0) print((unsigned long)n); else printUnsignedBase((unsigned long)n, base); }
    void print(long n, uint8_t base)          { if (base == 10 || base == 0) print(n); else printBase(n, base); }
    void print(unsigned long n, uint8_t base) { if (base == 10 || base == 0) print(n); else printUnsignedBase(n, base); }

    void println(void)                       { print("\n"); }
    void println(const char *s)              { print(s); println(); }
    void println(char c)                     { print(c); println(); }
    void println(int n)                      { print(n); println(); }
    void println(unsigned int n)             { print(n); println(); }
    void println(long n)                     { print(n); println(); }
    void println(unsigned long n)            { print(n); println(); }
    void println(int n, uint8_t base)        { print(n, base); println(); }
    void println(unsigned int n, uint8_t base) { print(n, base); println(); }
    void println(long n, uint8_t base)       { print(n, base); println(); }
    void println(unsigned long n, uint8_t base) { print(n, base); println(); }
    void println(double d, uint8_t digits = 2) { print(d, digits); println(); }

    void drawChangedString(int16_t x, int16_t y,
                           const char *new_str, const char *prev_str,
                           uint16_t fg, uint16_t bg, uint8_t scale = 1);

#if ST7735_ENABLE_PRINTF
    void printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#endif
#if defined(ST7735_PLAT_ARDUINO)
    void print(const __FlashStringHelper *ifs);
    void println(const __FlashStringHelper *ifs) { print(ifs); println(); }
    void print(const String &s)   { print(s.c_str()); }
    void println(const String &s) { print(s); println(); }
#endif

    uint16_t drawChar(int16_t x, int16_t y, uint16_t code, uint16_t fg, uint16_t bg, uint8_t scale);
    uint16_t drawChar(int16_t x, int16_t y, uint16_t code, uint16_t fg, uint8_t scale);
    void drawString(const char *s, int16_t x, int16_t y, uint16_t fg, uint16_t bg, uint8_t scale = 1);
    void drawStringAligned(const char *s, int16_t x, int16_t y, int16_t w,
                           uint8_t align, uint16_t fg, uint16_t bg, uint8_t scale = 1);
    void putStr5x7(uint8_t scale, uint16_t x, uint16_t y,
                   const char *str, uint16_t color, uint16_t bgcolor);
    uint16_t textWidth(const char *s) const;
    uint16_t textWidth(const char *s, uint8_t scale) const;
    uint16_t textHeight(uint8_t scale = 0) const;
    uint16_t lineHeight(uint8_t scale = 0) const;

#if ST7735_ENABLE_TERMINAL
    void setTerminal(int16_t x, int16_t y, int16_t w, int16_t h);
    void setTerminal(void) { _termOn = false; }
    void setTerminalBg(uint16_t c) {
        _termBg = c;
        if (_termOn) {
            fillRect(_termX, _termY, _termW, _termH, c);
            termRedraw();
        }
    }
    void termClear(void);
    bool terminalOn(void) const { return _termOn; }
    void termHwScroll(bool on);
#else
    void setTerminal(int16_t, int16_t, int16_t, int16_t) { _termOn = false; }
    void setTerminal(void) { _termOn = false; }
    void setTerminalBg(uint16_t) { }
    void termClear(void) { }
    bool terminalOn(void) const { return false; }
    void termHwScroll(bool) { }
#endif

private:
    void hwReset(void);
    void runInitTable(void);
    void csLow(void);  void csHigh(void);
    void dcLow(void);  void dcHigh(void);
    void rstLow(void); void rstHigh(void);

    void renderCharGI(int16_t x, int16_t y, uint16_t gi,
                      const st7735_font_t *f,
                      uint16_t fg, uint16_t bg, uint8_t scale, bool opaque);
    void drawCircleHelper(int16_t x0, int16_t y0, int16_t r,
                          uint8_t cornername, uint16_t color);
    void fillCircleHelper(int16_t x0, int16_t y0, int16_t r,
                          uint8_t corners, int16_t delta, uint16_t color);
    void writePixelsSwap(const uint16_t *px, uint32_t count);
    void drawFastVLines2(int16_t xa, int16_t xb, int16_t y, int16_t h, uint16_t color);
    void printBase(long n, uint8_t base);
    void printUnsignedBase(unsigned long u, uint8_t base);
    static const char *countLine(const char *p, size_t *out_len);

#if ST7735_ENABLE_TERMINAL
    void termPutChar(uint16_t ch);
    void termScroll(uint16_t rows);
    void termRedraw(void);
    bool termHwActivate(void);
    void termHwReset(void);
    uint16_t termHwRowLine(uint16_t r, uint16_t rows, uint16_t lineH) const;
#endif

    int8_t   _cs, _dc, _rst;
    uint8_t  _rotation;
    uint16_t _width, _height;
    uint8_t  _colstart, _rowstart, _xoff, _yoff;
#if !defined(__AVR__)
    uint32_t _spiHz;
#endif
    uint8_t  _madctlRgb;
    bool     _invertInit;
    const st7735_font_t *_font;
    uint8_t  _textScale;
    uint16_t _textFg, _textBg;
    bool     _textBgValid, _wrap;
    int16_t  _cx, _cy;
    uint8_t  _charBuf[ST7735_TEXT_MAX_PX * 2];
    bool     _termOn;
    uint8_t  _inWrite;
    int16_t  _wx0, _wx1, _wy0, _wy1;
#if ST7735_ENABLE_TERMINAL
    uint8_t  _termBuf[ST7735_TERM_ROWS][ST7735_TERM_COLS];
    int16_t  _termX, _termY, _termW, _termH;
    uint8_t  _termRow, _termCol;
    uint16_t _termBg;
    int16_t  _termTfa;
    uint16_t _termVsa, _termVspOff, _termHwLineH;
    bool     _termHwReq, _termHwOn;
#endif
};