#include "st7735.h"
#include <string.h>
#include "font5x7.h"
#include "font7x11.h"

const st7735_font_t font5x7 = {
    Font5x7, 5, 8, 1, 0, 0x20, 96, 0xA0, 96
};
const st7735_font_t font7x11 = {
    Font7x11, 7, 11, 1, 1, 0x20, 96, 0xA0, 96
};

/* Чтение констант из Flash: AVR и ESP8266 имеют разные пути к pgmspace.h */
#if defined(__AVR__) || defined(ESP8266)
  #if defined(__AVR__)
    #include <avr/pgmspace.h>
  #else
    #include <pgmspace.h>
  #endif
  #define ST7735_PGM     PROGMEM
  #define ST7735_RD8(a)  pgm_read_byte(a)
  #define ST7735_RD16(a) pgm_read_word(a)
#else
  #define ST7735_PGM
  #define ST7735_RD8(a)  (*(const uint8_t *)(a))
  /* Безопасное чтение 16 бит (little-endian, как pgm_read_word на AVR).
   * Побайтно — без UB на платформах, где unaligned 16-bit read запрещён
   * (ARM Cortex-M3/M4, Xtensa в strict-режиме). */
  static inline uint16_t st7735_rd16_safe(const void *p) {
      const uint8_t *b = (const uint8_t *)p;
      return (uint16_t)b[0] | ((uint16_t)b[1] << 8);   /* ← LE: b[0] — младший */
  }
  #define ST7735_RD16(a) st7735_rd16_safe(a)
#endif

/* ---------- SPI ---------- */
#if defined(ST7735_PLAT_ARDUINO)
void st7735_spi_write(const uint8_t *data, uint32_t len) {
#if defined(ESP32) || defined(ESP8266)
    SPI.writeBytes((uint8_t *)data, len);
#elif defined(__AVR__) && defined(SPDR) && defined(SPIF)
    if (!len) return;
    { volatile uint8_t s = SPSR; (void)s; volatile uint8_t d = SPDR; (void)d; }
    SPDR = *data++;
    while (--len) {
        uint8_t b = *data++;
        while (!(SPSR & (1 << SPIF)));
        SPDR = b;
    }
    while (!(SPSR & (1 << SPIF)));
#elif defined(__AVR__)
#error "st7735: на этом AVR нет SPDR/SPIF"
#else
    while (len--) SPI.transfer(*data++);
#endif
}
#endif

/* ---------- таблица инициализации ---------- */
#define ST7735_D 0x80
static const uint8_t ST7735_PGM st7735_init[] = {
    ST7735_SWRESET, ST7735_D | 0, 150,
    ST7735_SLPOUT,  ST7735_D | 0, 120,
    ST7735_FRMCTR1, 3, 0x01, 0x2C, 0x2D,
    ST7735_FRMCTR2, 3, 0x01, 0x2C, 0x2D,
    ST7735_FRMCTR3, 6, 0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D,
    ST7735_INVCTR,  1, 0x07,
    ST7735_PWCTR1,  3, 0xA2, 0x02, 0x84,
    ST7735_PWCTR2,  1, 0xC5,
    ST7735_PWCTR3,  2, 0x0A, 0x00,
    ST7735_PWCTR4,  2, 0x8A, 0x2A,
    ST7735_PWCTR5,  2, 0x8A, 0xEE,
    ST7735_VMCTR1,  1, 0x0E,
    ST7735_INVOFF,  0,
    ST7735_MADCTL,  1, ST7735_MADCTL_MX | ST7735_MADCTL_MY,
    ST7735_COLMOD,  ST7735_D | 1, 0x05, 10,
    ST7735_GMCTRP1, 16, 0x02,0x1C,0x07,0x12,0x37,0x32,0x29,0x2D,
                        0x29,0x25,0x2B,0x39,0x00,0x01,0x03,0x10,
    ST7735_GMCTRN1, 16, 0x03,0x1D,0x07,0x06,0x2E,0x2C,0x29,0x2D,
                        0x2E,0x2E,0x37,0x3F,0x00,0x00,0x02,0x10,
    ST7735_NORON,   ST7735_D | 0, 10,
    ST7735_DISPOFF, 0,
    0
};

/* ---------- Пины ---------- */
void ST7735::csLow(void) {
#if defined(ST7735_PLAT_ARDUINO)
    if (_cs >= 0) digitalWrite(_cs, LOW);
#else
    ST7735_CS_LOW();
#endif
}
void ST7735::csHigh(void) {
#if defined(ST7735_PLAT_ARDUINO)
    if (_cs >= 0) digitalWrite(_cs, HIGH);
#else
    ST7735_CS_HIGH();
#endif
}
void ST7735::dcLow(void) {
#if defined(ST7735_PLAT_ARDUINO)
    if (_dc >= 0) digitalWrite(_dc, LOW);
#else
    ST7735_DC_LOW();
#endif
}
void ST7735::dcHigh(void) {
#if defined(ST7735_PLAT_ARDUINO)
    if (_dc >= 0) digitalWrite(_dc, HIGH);
#else
    ST7735_DC_HIGH();
#endif
}
void ST7735::rstLow(void) {
#if defined(ST7735_PLAT_ARDUINO)
    if (_rst >= 0) digitalWrite(_rst, LOW);
#else
    ST7735_RST_LOW();
#endif
}
void ST7735::rstHigh(void) {
#if defined(ST7735_PLAT_ARDUINO)
    if (_rst >= 0) digitalWrite(_rst, HIGH);
#else
    ST7735_RST_HIGH();
#endif
}

void ST7735::startWrite(void) {
    if (_inWrite++ == 0) {
#if defined(ST7735_PLAT_ARDUINO) && !defined(__AVR__)
        SPI.beginTransaction(SPISettings(_spiHz, MSBFIRST, SPI_MODE0));
#endif
        csLow();
    }
}
void ST7735::endWrite(void) {
    if (_inWrite == 0) return;
    if (--_inWrite == 0) {
        csHigh();
#if defined(ST7735_PLAT_ARDUINO) && !defined(__AVR__)
        SPI.endTransaction();
#endif
    }
}

/* ---------- Инициализация ---------- */
ST7735::ST7735(int8_t cs, int8_t dc, int8_t rst, uint8_t tab)
    : _cs(cs), _dc(dc), _rst(rst), _rotation(0),
      _width(128), _height(160),
      _colstart(0), _rowstart(0), _xoff(0), _yoff(0),
#if !defined(__AVR__)
      _spiHz(8000000UL),
#endif
      _madctlRgb(ST7735_MADCTL_COLOR), _invertInit(false),
      _font(&font5x7), _textScale(1),
      _textFg(COLOR565_WHITE), _textBg(COLOR565_BLACK),
      _textBgValid(false), _wrap(true), _cx(0), _cy(0),
      _termOn(false), _inWrite(0)
#if ST7735_ENABLE_TERMINAL
      , _termX(0), _termY(0), _termW(0), _termH(0),
        _termRow(0), _termCol(0), _termBg(COLOR565_BLACK),
        _termTfa(0), _termVsa(0), _termVspOff(0), _termHwLineH(0),
        _termHwReq(false), _termHwOn(false)
#endif
{
    memset(_charBuf, 0, sizeof(_charBuf));
#if ST7735_ENABLE_TERMINAL
    memset(_termBuf, 0, sizeof(_termBuf));
#endif
    _wx0 = _wx1 = _wy0 = _wy1 = -1;
    switch (tab) {
        case ST7735R_GREEN: case ST7735R_GREEN3:
            _colstart = 2; _rowstart = 1; break;
        default:
            _colstart = 0; _rowstart = 0; break;
    }
    if (tab == ST7735R_GREEN3) _invertInit = true;
    _madctlRgb = (tab == ST7735R_BLACK) ? ST7735_MADCTL_RGB : ST7735_MADCTL_BGR;
}

void ST7735::begin(uint32_t spiHz) {
#if defined(ST7735_PLAT_ARDUINO)
#if defined(__AVR__)
    (void)spiHz;
    if (_cs >= 0) pinMode(_cs, OUTPUT);
    if (_dc >= 0) pinMode(_dc, OUTPUT);
    if (_rst >= 0) pinMode(_rst, OUTPUT);
    pinMode(SS, OUTPUT);
    digitalWrite(SS, HIGH);
    pinMode(MOSI, OUTPUT);
    pinMode(SCK, OUTPUT);
    pinMode(MISO, INPUT);
    SPCR = (1 << SPE) | (1 << MSTR);
    SPSR = (1 << SPI2X);
#else
    _spiHz = spiHz;
    if (_cs >= 0) pinMode(_cs, OUTPUT);
    if (_dc >= 0) pinMode(_dc, OUTPUT);
    if (_rst >= 0) pinMode(_rst, OUTPUT);
    SPI.begin();
#endif
#else
    (void)spiHz;
#endif
    csHigh(); dcHigh();
    hwReset();
    runInitTable();
    if (_invertInit) invertDisplay(true);
    setRotation(0);
    fillScreen(COLOR565_BLACK);
    setDisplayOn(true);
    ST7735_DELAY_MS(25);
    _cx = 0; _cy = 0;
}

void ST7735::hwReset(void) {
    csHigh();
    rstHigh(); ST7735_DELAY_MS(5);
    rstLow();  ST7735_DELAY_MS(5);
    rstHigh(); ST7735_DELAY_MS(120);
}

void ST7735::runInitTable(void) {
    _wx0 = _wx1 = _wy0 = _wy1 = -1;
    const uint8_t *p = st7735_init;
    uint8_t cmd, buf[16];
    startWrite();
    while ((cmd = ST7735_RD8(p++)) != 0) {
        uint8_t n = ST7735_RD8(p++), argc = n & 0x1F;
        writeCommand(cmd);
        for (uint8_t j = 0; j < argc; j++) buf[j] = ST7735_RD8(p++);
        if (argc) st7735_spi_write(buf, argc);
        if (n & ST7735_D) ST7735_DELAY_MS(ST7735_RD8(p++));
    }
    endWrite();
}

/* ---------- Низкий уровень ---------- */
void ST7735::writeCommand(uint8_t c) {
    dcLow(); st7735_spi_write(&c, 1); dcHigh();
}
void ST7735::writeData8(uint8_t d) { st7735_spi_write(&d, 1); }
void ST7735::writeData16(uint16_t d) {
    uint8_t b[2] = { (uint8_t)(d >> 8), (uint8_t)d };
    st7735_spi_write(b, 2);
}

void ST7735::setAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    x0 += _xoff; y0 += _yoff; x1 += _xoff; y1 += _yoff;
    uint8_t b[4];
    if (x0 != _wx0 || x1 != _wx1) {
        writeCommand(ST7735_CASET);
        b[0] = (uint8_t)(x0 >> 8); b[1] = (uint8_t)x0;
        b[2] = (uint8_t)(x1 >> 8); b[3] = (uint8_t)x1;
        st7735_spi_write(b, 4);
        _wx0 = x0; _wx1 = x1;
    }
    if (y0 != _wy0 || y1 != _wy1) {
        writeCommand(ST7735_RASET);
        b[0] = (uint8_t)(y0 >> 8); b[1] = (uint8_t)y0;
        b[2] = (uint8_t)(y1 >> 8); b[3] = (uint8_t)y1;
        st7735_spi_write(b, 4);
        _wy0 = y0; _wy1 = y1;
    }
    writeCommand(ST7735_RAMWR);
}

#if defined(__AVR__) && defined(SPDR) && defined(SPIF)
void ST7735::writeColor(uint16_t color, uint32_t count) {
    if (!count) return;
    const uint8_t hi = (uint8_t)(color >> 8), lo = (uint8_t)color;
    { volatile uint8_t s = SPSR; (void)s; volatile uint8_t d = SPDR; (void)d; }
    SPDR = hi;
    for (;;) {
        while (!(SPSR & (1 << SPIF)));
        SPDR = lo;
        if (--count == 0) break;
        while (!(SPSR & (1 << SPIF)));
        SPDR = hi;
    }
    while (!(SPSR & (1 << SPIF)));
}
#else
void ST7735::writeColor(uint16_t color, uint32_t count) {
    if (!count) return;
    uint8_t buf[ST7735_CHUNK * 2];
    uint8_t hi = (uint8_t)(color >> 8), lo = (uint8_t)color;
    uint16_t full = (count > ST7735_CHUNK) ? ST7735_CHUNK : (uint16_t)count;
    for (uint16_t i = 0; i < full; i++) { buf[2*i] = hi; buf[2*i+1] = lo; }
    while (count >= ST7735_CHUNK) {
        st7735_spi_write(buf, ST7735_CHUNK * 2);
        count -= ST7735_CHUNK;
    }
    if (count) st7735_spi_write(buf, (uint32_t)count * 2);
}
#endif

void ST7735::writePixels(const uint16_t *colors, uint32_t count) {
    uint8_t buf[ST7735_CHUNK * 2];
    while (count) {
        uint32_t n = (count > ST7735_CHUNK) ? ST7735_CHUNK : count;
        for (uint32_t i = 0; i < n; i++) {
            uint16_t c = *colors++;
            buf[2*i] = (uint8_t)(c >> 8);
            buf[2*i+1] = (uint8_t)c;
        }
        st7735_spi_write(buf, n * 2);
        count -= n;
    }
}

void ST7735::writePixelsBytes(const uint8_t *bytes, uint32_t count) {
    while (count) {
        uint32_t n = (count > ST7735_CHUNK) ? ST7735_CHUNK : count;
        st7735_spi_write(bytes, n * 2);
        bytes += n * 2;
        count -= n;
    }
}

/* ---------- Ориентация ---------- */
void ST7735::setRotation(uint8_t r) {
    _rotation = r & 3;
    _wx0 = _wx1 = _wy0 = _wy1 = -1;
    uint8_t madctl = _madctlRgb;
    switch (_rotation) {
        case 0:  madctl |= ST7735_MADCTL_MX | ST7735_MADCTL_MY;
                 _xoff = _colstart; _yoff = _rowstart; _width = 128; _height = 160; break;
        case 1:  madctl |= ST7735_MADCTL_MY | ST7735_MADCTL_MV;
                 _xoff = _rowstart; _yoff = _colstart; _width = 160; _height = 128; break;
        case 2:  _xoff = _colstart; _yoff = _rowstart; _width = 128; _height = 160; break;
        default: madctl |= ST7735_MADCTL_MX | ST7735_MADCTL_MV;
                 _xoff = _rowstart; _yoff = _colstart; _width = 160; _height = 128; break;
    }
    startWrite();
    writeCommand(ST7735_MADCTL);
    writeData8(madctl);
    endWrite();
#if ST7735_ENABLE_TERMINAL
    if (_termHwOn) {
        _termHwOn = false;
        setScrollArea(0, (int16_t)_height, 0);
        scrollTo(0);
    }
#endif
}
void ST7735::setOffsets(uint8_t colstart, uint8_t rowstart) {
    _colstart = colstart; _rowstart = rowstart;
    setRotation(_rotation);
}

/* ---------- Примитивы ---------- */
void ST7735::drawPixel(int16_t x, int16_t y, uint16_t color) {
    if ((uint16_t)x >= (uint16_t)_width || (uint16_t)y >= (uint16_t)_height) return;
    startWrite();
    setAddrWindow(x, y, x, y);
    uint8_t b[2] = { (uint8_t)(color >> 8), (uint8_t)color };
    st7735_spi_write(b, 2);
    endWrite();
}

void ST7735::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    int32_t X0 = x, Y0 = y, X1 = (int32_t)x + w - 1, Y1 = (int32_t)y + h - 1;
    if (X1 < X0 || Y1 < Y0) return;
    if (X0 < 0) X0 = 0;
    if (Y0 < 0) Y0 = 0;
    if (X1 >= (int32_t)_width)  X1 = (int32_t)_width - 1;
    if (Y1 >= (int32_t)_height) Y1 = (int32_t)_height - 1;
    if (X0 > X1 || Y0 > Y1) return;
    startWrite();
    setAddrWindow((int16_t)X0, (int16_t)Y0, (int16_t)X1, (int16_t)Y1);
    writeColor(color, (uint32_t)(X1 - X0 + 1) * (uint32_t)(Y1 - Y0 + 1));
    endWrite();
}

void ST7735::drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    if (w < 1) return;
    int32_t x1 = (int32_t)x + w - 1;
    if (x < 0) x = 0;
    if (x1 >= (int32_t)_width) x1 = (int32_t)_width - 1;
    if (x > x1 || (uint16_t)y >= (uint16_t)_height) return;
    startWrite();
    setAddrWindow(x, y, (int16_t)x1, y);
    writeColor(color, (uint32_t)(x1 - x + 1));
    endWrite();
}

void ST7735::drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
    if (x < 0 || x >= (int16_t)_width) return;
    int32_t Y0 = y, Y1 = (int32_t)y + h - 1;
    if (Y1 < Y0) return;
    if (Y0 < 0) Y0 = 0;
    if (Y1 >= (int32_t)_height) Y1 = (int32_t)_height - 1;
    if (Y0 > Y1) return;
    startWrite();
    setAddrWindow(x, (int16_t)Y0, x, (int16_t)Y1);
    writeColor(color, (uint32_t)(Y1 - Y0 + 1));
    endWrite();
}

void ST7735::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    startWrite();
    drawFastHLine(x, y, w, color);
    if (h > 1) drawFastHLine(x, (int16_t)((int32_t)y + h - 1), w, color);
    if (h > 2) {
        drawFastVLine(x, (int16_t)(y + 1), (int16_t)(h - 2), color);
        if (w > 1)
            drawFastVLine((int16_t)((int32_t)x + w - 1), (int16_t)(y + 1),
                          (int16_t)(h - 2), color);
    }
    endWrite();
}

/* ---------- drawProgressBar: риски только в зоне изменения ---------- */
void ST7735::drawProgressBar(int16_t x, int16_t y, int16_t w, int16_t h,
                             int32_t value, int32_t prev, int32_t vmax,
                             uint16_t fg, uint16_t bg, uint16_t border) {
    if (w < 3 || h < 3 || vmax <= 0) return;
    const int32_t iw = w - 2;
    if (value < 0) value = 0; else if (value > vmax) value = vmax;
    uint32_t vm = (uint32_t)vmax, v = (uint32_t)value;
    uint32_t p  = (prev > 0) ? (uint32_t)((prev > vmax) ? vmax : prev) : 0;
    while (vm > (uint32_t)iw * 256UL) { vm >>= 1; v >>= 1; p >>= 1; }
    const int32_t nf = (int32_t)((uint32_t)iw * v / vm);
    const int32_t pf = (int32_t)((uint32_t)iw * p / vm);
    startWrite();
    if (prev < 0) {
	    drawRect(x, y, w, h, border);
	    fillRect(x + 1, y + 1, (int16_t)nf, h - 2, fg);
	    fillRect((int16_t)(x + 1 + nf), y + 1, (int16_t)(iw - nf), h - 2, bg);
	for (uint8_t i = 1; i < 10; i++) {
        int16_t tx = x + 1 + (int16_t)((int32_t)iw * i / 10);
        drawFastVLine(tx, y + 1, h - 2, (tx < x + 1 + (int16_t)nf) ? bg : border);
        }
    } else if (nf != pf) {
     if (nf > pf)      fillRect((int16_t)(x + 1 + pf), y + 1, (int16_t)(nf - pf), h - 2, fg);
      else if (nf < pf) fillRect((int16_t)(x + 1 + nf), y + 1, (int16_t)(pf - nf), h - 2, bg);
     // Риски только в зоне изменения
     const int16_t lo = x + 1 + (int16_t)((nf < pf) ? nf : pf);
     const int16_t hi = x + 1 + (int16_t)((nf > pf) ? nf : pf);
     for (uint8_t i = 1; i < 10; i++) {
        int16_t tx = x + 1 + (int16_t)((int32_t)iw * i / 10);
        if (tx >= lo && tx <= hi)
            drawFastVLine(tx, y + 1, h - 2, (tx < x + 1 + (int16_t)nf) ? bg : border);
       }
    }
    endWrite();
}

/* ---------- drawCircleHelper: сегментная версия ---------- */
void ST7735::drawCircleHelper(int16_t x0, int16_t y0, int16_t r,
                              uint8_t cornername, uint16_t color) {
    if (r <= 0) return;
    int16_t f = 1 - r, ddF_x = 1, ddF_y = -2 * r;
    int16_t x = 0, y = r;
    int16_t segStartX = 0;
    while (x <= y) {
        if (f >= 0) {
            int16_t len = x - segStartX + 1;
            if (len > 0) {
                if (cornername & 0x04) { drawFastHLine(x0 + segStartX, y0 + y, len, color);
                                         drawFastVLine(x0 + y, y0 + segStartX, len, color); }
                if (cornername & 0x02) { drawFastHLine(x0 + segStartX, y0 - y, len, color);
                                         drawFastVLine(x0 + y, y0 - x, len, color); }
                if (cornername & 0x08) { drawFastHLine(x0 - x, y0 + y, len, color);
                                         drawFastVLine(x0 - y, y0 + segStartX, len, color); }
                if (cornername & 0x01) { drawFastHLine(x0 - x, y0 - y, len, color);
                                         drawFastVLine(x0 - y, y0 - x, len, color); }
            }
            segStartX = x + 1;
            y--; ddF_y += 2; f += ddF_y;
        }
        x++; ddF_x += 2; f += ddF_x;
    }
    /* Хвост: формулы те же, что в цикле; x уже инкрементирован */
    int16_t len = x - segStartX;
	if (len > 0) {
	    if (cornername & 0x04) { drawFastHLine(x0 + segStartX, y0 + y, len, color);
	                             drawFastVLine(x0 + y, y0 + segStartX, len, color); }
	    if (cornername & 0x02) { drawFastHLine(x0 + segStartX, y0 - y, len, color);
	                             drawFastVLine(x0 + y, y0 - (x - 1), len, color); }  // x-1
	    if (cornername & 0x08) { drawFastHLine(x0 - (x - 1), y0 + y, len, color);
	                             drawFastVLine(x0 - y, y0 + segStartX, len, color); }
	    if (cornername & 0x01) { drawFastHLine(x0 - (x - 1), y0 - y, len, color);
	                             drawFastVLine(x0 - y, y0 - (x - 1), len, color); }  // x-1
	}
}

void ST7735::fillCircleHelper(int16_t x0, int16_t y0, int16_t r,
                              uint8_t corners, int16_t delta, uint16_t color) {
    if (r <= 0) return;
    int16_t f = 1 - r, ddF_x = 1, ddF_y = -2 * r;
    int16_t x = 0, y = r, px = 0, py = r;
    delta++;
    while (x < y) {
        if (f >= 0) { y--; ddF_y += 2; f += ddF_y; }
        x++; ddF_x += 2; f += ddF_x;
        if (x < (y + 1)) {
            if (corners & 1) drawFastVLine(x0 + x, y0 - y, 2 * y + delta, color);
            if (corners & 2) drawFastVLine(x0 - x, y0 - y, 2 * y + delta, color);
        }
        if (y != py) {
            if (corners & 1) drawFastVLine(x0 + py, y0 - px, 2 * px + delta, color);
            if (corners & 2) drawFastVLine(x0 - py, y0 - px, 2 * px + delta, color);
            py = y;
        }
        px = x;
    }
}

/* ---------- drawCircle через drawCircleHelper ---------- */
void ST7735::drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color) {
    if (r <= 0) return;
    if ((int32_t)x0 + r < 0 || (int32_t)x0 - r >= (int32_t)_width ||
        (int32_t)y0 + r < 0 || (int32_t)y0 - r >= (int32_t)_height) return;
    startWrite();
    drawCircleHelper(x0, y0, r, 0x0F, color);
    endWrite();
}

/* ---------- fillCircle через drawFastVLines2 ---------- */
void ST7735::fillCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color) {
    if (r <= 0) return;
    if (r > 16000) r = 16000;
    if ((int32_t)x0 + r < 0 || (int32_t)x0 - r >= (int32_t)_width ||
        (int32_t)y0 + r < 0 || (int32_t)y0 - r >= (int32_t)_height) return;
    int16_t x = 0, y = r;
    int32_t d = 1 - r;
    startWrite();
    while (x <= y) {
        const bool dec = (d >= 0);
        drawFastVLines2(x0 + x, x0 - x, y0 - y, 2 * y + 1, color);
        if (dec && x != y)
            drawFastVLines2(x0 + y, x0 - y, y0 - x, 2 * x + 1, color);
        if (dec) { d += 2 * ((int32_t)x - y) + 5; y--; }
        else     { d += 2 * (int32_t)x + 3; }
        x++;
    }
    endWrite();
}

/* ---------- drawFastVLines2: делегирование в writeColor ---------- */
void ST7735::drawFastVLines2(int16_t xa, int16_t xb, int16_t y, int16_t h,
                             uint16_t color) {
    if (h <= 0) return;
    int32_t y0 = y, y1 = (int32_t)y + h - 1;
    if (y0 < 0) y0 = 0;
    if (y1 >= (int32_t)_height) y1 = (int32_t)_height - 1;
    if (y0 > y1) return;
    int16_t h_clipped = (int16_t)(y1 - y0 + 1);
    int16_t y_end = (int16_t)(y0 + h_clipped - 1);
    bool own = !_inWrite;
    if (own) startWrite();
    if (xa >= 0 && xa < (int16_t)_width) {
        setAddrWindow(xa, (int16_t)y0, xa, y_end);
        writeColor(color, (uint32_t)h_clipped);
    }
    if (xb != xa && xb >= 0 && xb < (int16_t)_width) {
        setAddrWindow(xb, (int16_t)y0, xb, y_end);
        writeColor(color, (uint32_t)h_clipped);
    }
    if (own) endWrite();
}

/* ---------- Эллипсы ---------- */
static uint16_t st7735_isqrt(uint32_t v) {
    uint32_t r = 0, b = 1UL << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return (uint16_t)r;
}
static int32_t st7735_ellipseHalfW(int32_t rx, int32_t ry, int32_t dy) {
    int32_t ry2 = ry * ry;
    int32_t num = rx * rx * (ry2 - dy * dy);
    return st7735_isqrt((uint32_t)((num + ry2 / 2) / ry2));
}

void ST7735::fillEllipse(int16_t x0, int16_t y0, int16_t rx, int16_t ry, uint16_t color) {
    if (rx < 0 || ry < 0) return;
    if (rx > 180) rx = 180;
    if (ry > 180) ry = 180;
    if (ry == 0) { drawFastHLine(x0 - rx, y0, 2 * rx + 1, color); return; }
    if (rx == 0) { drawFastVLine(x0, y0 - ry, 2 * ry + 1, color); return; }
    startWrite();
    for (int32_t dy = 0; dy <= ry; dy++) {
        int32_t xo = st7735_ellipseHalfW(rx, ry, dy);
        drawFastHLine((int16_t)(x0 - xo), (int16_t)(y0 + dy), (int16_t)(2 * xo + 1), color);
        if (dy) drawFastHLine((int16_t)(x0 - xo), (int16_t)(y0 - dy), (int16_t)(2 * xo + 1), color);
    }
    endWrite();
}

void ST7735::drawEllipse(int16_t x0, int16_t y0, int16_t rx, int16_t ry, uint16_t color) {
    if (rx < 0 || ry < 0) return;
    if (rx > 180) rx = 180;
    if (ry > 180) ry = 180;
    if (ry == 0) { drawFastHLine(x0 - rx, y0, 2 * rx + 1, color); return; }
    if (rx == 0) { drawFastVLine(x0, y0 - ry, 2 * ry + 1, color); return; }
    startWrite();
    int32_t xn = st7735_ellipseHalfW(rx, ry, 0);
    for (int32_t dy = 0; dy <= ry; dy++) {
        if (dy == ry) {
            drawPixel(x0, y0 + ry, color);
            drawPixel(x0, y0 - ry, color);
            break;
        }
        int32_t xo = xn;
        xn = st7735_ellipseHalfW(rx, ry, dy + 1);
        int32_t xi = xn + 1; if (xi > xo) xi = xo;
        int16_t len = (int16_t)(xo - xi + 1);
        drawFastHLine((int16_t)(x0 + xi), (int16_t)(y0 + dy), len, color);
        drawFastHLine((int16_t)(x0 - xo), (int16_t)(y0 + dy), len, color);
        if (dy) {
            drawFastHLine((int16_t)(x0 + xi), (int16_t)(y0 - dy), len, color);
            drawFastHLine((int16_t)(x0 - xo), (int16_t)(y0 - dy), len, color);
        }
    }
    endWrite();
}

/* ---------- Скруглённые прямоугольники ---------- */
void ST7735::drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h,
                           int16_t r, uint16_t color) {
    if (w <= 0 || h <= 0 || r < 0) return;
    int16_t max_r = ((w < h) ? w : h) / 2;
    if (r > max_r) r = max_r;
    startWrite();
    drawFastHLine(x + r, y, w - 2 * r, color);
    drawFastHLine(x + r, y + h - 1, w - 2 * r, color);
    drawFastVLine(x, y + r, h - 2 * r, color);
    drawFastVLine(x + w - 1, y + r, h - 2 * r, color);
    drawCircleHelper(x + r, y + r, r, 1, color);
    drawCircleHelper(x + w - r - 1, y + r, r, 2, color);
    drawCircleHelper(x + w - r - 1, y + h - r - 1, r, 4, color);
    drawCircleHelper(x + r, y + h - r - 1, r, 8, color);
    endWrite();
}

void ST7735::fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h,
                           int16_t r, uint16_t color) {
    if (w <= 0 || h <= 0 || r < 0) return;
    int16_t max_r = ((w < h) ? w : h) / 2;
    if (r > max_r) r = max_r;
    startWrite();
    fillRect(x + r, y, w - 2 * r, h, color);
    fillCircleHelper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, color);
    fillCircleHelper(x + r, y + r, r, 2, h - 2 * r - 1, color);
    endWrite();
}

/* ---------- Треугольники ---------- */
void ST7735::drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                          int16_t x2, int16_t y2, uint16_t color) {
    startWrite();
    drawLine(x0, y0, x1, y1, color);
    drawLine(x1, y1, x2, y2, color);
    drawLine(x2, y2, x0, y0, color);
    endWrite();
}

void ST7735::fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                          int16_t x2, int16_t y2, uint16_t color) {
    if (y0 > y1) { int16_t t=x0; x0=x1; x1=t; t=y0; y0=y1; y1=t; }
    if (y1 > y2) { int16_t t=x1; x1=x2; x2=t; t=y1; y1=y2; y2=t; }
    if (y0 > y1) { int16_t t=x0; x0=x1; x1=t; t=y0; y0=y1; y1=t; }
    startWrite();
    if (y0 == y2) {
        int16_t a = x0, b = x0;
        if (x1 < a) a = x1; else if (x1 > b) b = x1;
        if (x2 < a) a = x2; else if (x2 > b) b = x2;
        drawFastHLine(a, y0, b - a + 1, color);
        endWrite(); return;
    }
    int16_t dx01 = x1 - x0, dy01 = y1 - y0;
    int16_t dx02 = x2 - x0, dy02 = y2 - y0;
    int16_t dx12 = x2 - x1, dy12 = y2 - y1;
    int32_t sa = 0, sb = 0;
    int16_t last = (y1 == y2) ? y1 : y1 - 1;
    int16_t y;
    for (y = y0; y <= last; y++) {
        int16_t a = (int16_t)((int32_t)x0 + sa / dy01);
        int16_t b = (int16_t)((int32_t)x0 + sb / dy02);
        sa += dx01; sb += dx02;
        if (a > b) { int16_t t = a; a = b; b = t; }
        drawFastHLine(a, y, b - a + 1, color);
    }
    sa = (int32_t)dx12 * (y - y1);
    sb = (int32_t)dx02 * (y - y0);
    for (; y <= y2; y++) {
        int16_t a = (int16_t)((int32_t)x1 + sa / dy12);
        int16_t b = (int16_t)((int32_t)x0 + sb / dy02);
        sa += dx12; sb += dx02;
        if (a > b) { int16_t t = a; a = b; b = t; }
        drawFastHLine(a, y, b - a + 1, color);
    }
    endWrite();
}

/* ---------- drawLine: Bresenham с пакетированием ---------- */
void ST7735::drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
    if ((x0 < 0 && x1 < 0) || (y0 < 0 && y1 < 0) ||
        (x0 >= (int16_t)_width && x1 >= (int16_t)_width) ||
        (y0 >= (int16_t)_height && y1 >= (int16_t)_height)) return;
    if (x0 == x1) {
        if (x0 < 0 || x0 >= (int16_t)_width) return;
        int32_t yA = y0, yB = y1;
        if (yA > yB) { int32_t t = yA; yA = yB; yB = t; }
        if (yA < 0) yA = 0;
        if (yB >= (int32_t)_height) yB = (int32_t)_height - 1;
        if (yA > yB) return;
        drawFastVLine(x0, (int16_t)yA, (int16_t)(yB - yA + 1), color);
        return;
    }
    if (y0 == y1) {
        if (y0 < 0 || y0 >= (int16_t)_height) return;
        int32_t xA = x0, xB = x1;
        if (xA > xB) { int32_t t = xA; xA = xB; xB = t; }
        if (xA < 0) xA = 0;
        if (xB >= (int32_t)_width) xB = (int32_t)_width - 1;
        if (xA > xB) return;
        drawFastHLine((int16_t)xA, y0, (int16_t)(xB - xA + 1), color);
        return;
    }
    int32_t dx = (x1 > x0) ? (int32_t)x1 - x0 : (int32_t)x0 - x1;
    int32_t dy = (y1 > y0) ? (int32_t)y1 - y0 : (int32_t)y0 - y1;
    int32_t sx = (x0 < x1) ? 1 : -1, sy = (y0 < y1) ? 1 : -1;
    bool steep = dy > dx;
    int32_t major = steep ? dy : dx, minor = steep ? dx : dy;
    int32_t err = major / 2;
    int32_t runStart = steep ? y0 : x0;
    int32_t runMinor = steep ? x0 : y0;
    int32_t step = steep ? sy : sx;
    int32_t pos = runStart;
    startWrite();
    for (int32_t i = 0; i <= major; i++) {
        bool last = (i == major);
        bool change = false;
        int32_t nextMinor = runMinor;
        if (!last) {
            err -= minor;
            if (err < 0) {
                err += major;
                nextMinor = runMinor + (steep ? sx : sy);
                change = true;
            }
        }
        if (change || last) {
            int32_t a = (runStart < pos) ? runStart : pos;
            int32_t len = ((runStart < pos) ? pos - runStart : runStart - pos) + 1;
            if (steep) drawFastVLine((int16_t)runMinor, (int16_t)a, (int16_t)len, color);
            else       drawFastHLine((int16_t)a, (int16_t)runMinor, (int16_t)len, color);
            runMinor = nextMinor;
            runStart = pos + step;
        }
        pos += step;
    }
    endWrite();
}

/* ---------- Arc ---------- */
#if ST7735_ENABLE_ARC
#include <math.h>
void ST7735::fillArc(int16_t x0, int16_t y0, int16_t rOut, int16_t rIn,
                     int16_t startDeg, int16_t endDeg, uint16_t color) {
    if (rOut <= 0 || rIn < 0 || rIn >= rOut) return;
    if (rOut > 200) rOut = 200;
    int32_t sweep = (int32_t)endDeg - startDeg;
    if (sweep <= 0) return;
    const bool full = (sweep >= 360);
    const float k = 0.01745329252f;
    const int32_t ss = (int32_t)(sinf(startDeg * k) * 1024), cs = (int32_t)(cosf(startDeg * k) * 1024);
    const int32_t se = (int32_t)(sinf(endDeg * k) * 1024), ce = (int32_t)(cosf(endDeg * k) * 1024);
    const int32_t ro2 = (int32_t)rOut * rOut, ri2 = (int32_t)rIn * rIn;
    int32_t xmin = -rOut, xmax = rOut;
    if (x0 + xmin < 0) xmin = -x0;
    if (x0 + xmax >= (int32_t)_width) xmax = (int32_t)_width - 1 - x0;
    if (xmin > xmax) return;
    startWrite();
    for (int32_t dy = -rOut; dy <= rOut; dy++) {
        int32_t y = (int32_t)y0 + dy;
        if (y < 0 || y >= (int32_t)_height) continue;
        const int32_t up = -dy;
        int32_t run = 0, runStart = 0;
        for (int32_t dx = xmin; dx <= xmax + 1; dx++) {
            bool in = false;
            if (dx <= xmax) {
                int32_t d2 = dx * dx + dy * dy;
                if (d2 <= ro2 && d2 >= ri2) {
                    if (full) in = true;
                    else {
                        int32_t c0 = cs * dx - ss * up;
                        int32_t c1 = ce * dx - se * up;
                        in = (sweep <= 180) ? (c0 >= 0 && c1 <= 0) : (c0 >= 0 || c1 <= 0);
                    }
                }
            }
            if (in) { if (!run) runStart = dx; run++; }
            else if (run) {
                drawFastHLine((int16_t)(x0 + runStart), (int16_t)y, (int16_t)run, color);
                run = 0;
            }
        }
    }
    endWrite();
}
#endif

/* ---------- Изображения ---------- */
void ST7735::writePixelsSwap(const uint16_t *px, uint32_t count) {
    uint8_t buf[ST7735_CHUNK * 2];
    while (count) {
        uint32_t n = (count > ST7735_CHUNK) ? ST7735_CHUNK : count;
        for (uint32_t i = 0; i < n; i++) {
            uint16_t c = ST7735_RD16(px + i);
            buf[2*i] = (uint8_t)(c >> 8);
            buf[2*i+1] = (uint8_t)c;
        }
        st7735_spi_write(buf, n * 2);
        px += n; count -= n;
    }
}

static bool st7735_clipImage(int16_t x, int16_t y, int16_t w, int16_t h,
                             uint16_t scrW, uint16_t scrH,
                             int32_t &X0, int32_t &Y0, int32_t &X1, int32_t &Y1,
                             uint32_t &skipL, uint32_t &skipT) {
    X0 = x; Y0 = y;
    X1 = (int32_t)x + w - 1; Y1 = (int32_t)y + h - 1;
    skipL = 0; skipT = 0;
    if (X0 < 0) { skipL = (uint32_t)(-X0); X0 = 0; }
    if (Y0 < 0) { skipT = (uint32_t)(-Y0); Y0 = 0; }
    if (X1 >= (int32_t)scrW) X1 = (int32_t)scrW - 1;
    if (Y1 >= (int32_t)scrH) Y1 = (int32_t)scrH - 1;
    return !(X0 > X1 || Y0 > Y1);
}

void ST7735::drawImage(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px) {
    if (!px || w < 1 || h < 1) return;
    int32_t X0, Y0, X1, Y1; uint32_t skipL, skipT;
    if (!st7735_clipImage(x, y, w, h, _width, _height, X0, Y0, X1, Y1, skipL, skipT)) return;
    const uint16_t *src = px + skipT * (uint32_t)w + skipL;
    uint32_t sendPix = (uint32_t)(X1 - X0 + 1), rows = (uint32_t)(Y1 - Y0 + 1);
    startWrite();
    setAddrWindow((int16_t)X0, (int16_t)Y0, (int16_t)X1, (int16_t)Y1);
    if (skipL == 0 && sendPix == (uint32_t)w) writePixelsSwap(src, sendPix * rows);
    else for (uint32_t r = 0; r < rows; r++) { writePixelsSwap(src, sendPix); src += w; }
    endWrite();
}

void ST7735::drawImageRAM(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px) {
    if (!px || w < 1 || h < 1) return;
    int32_t X0, Y0, X1, Y1; uint32_t skipL, skipT;
    if (!st7735_clipImage(x, y, w, h, _width, _height, X0, Y0, X1, Y1, skipL, skipT)) return;
    const uint16_t *src = px + skipT * (uint32_t)w + skipL;
    uint32_t sendPix = (uint32_t)(X1 - X0 + 1), rows = (uint32_t)(Y1 - Y0 + 1);
    startWrite();
    setAddrWindow((int16_t)X0, (int16_t)Y0, (int16_t)X1, (int16_t)Y1);
    if (skipL == 0 && sendPix == (uint32_t)w) writePixels(src, sendPix * rows);
    else for (uint32_t r = 0; r < rows; r++) { writePixels(src, sendPix); src += w; }
    endWrite();
}

void ST7735::drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h,
                        const uint8_t *bmp, uint16_t fg) {
    if (!bmp || w < 1 || h < 1) return;
    int32_t X0, Y0, X1, Y1; uint32_t skipL, skipT;
    if (!st7735_clipImage(x, y, w, h, _width, _height, X0, Y0, X1, Y1, skipL, skipT)) return;
    const uint32_t bpr = ((uint32_t)w + 7) >> 3;
    const uint8_t *src = bmp + skipT * bpr;
    startWrite();
    for (int32_t sy = Y0; sy <= Y1; sy++, src += bpr) {
        int32_t run = 0;
        for (int32_t sx = X0; sx <= X1 + 1; sx++) {
            bool on = false;
            if (sx <= X1) {
                uint32_t col = (uint32_t)(sx - x);
                on = (ST7735_RD8(&src[col >> 3]) & (uint8_t)(0x80u >> (col & 7))) != 0;
            }
            if (on) run++;
            else if (run) {
                setAddrWindow((int16_t)(sx - run), (int16_t)sy, (int16_t)(sx - 1), (int16_t)sy);
                writeColor(fg, (uint32_t)run);
                run = 0;
            }
        }
    }
    endWrite();
}

void ST7735::drawBitmapRAM(int16_t x, int16_t y, int16_t w, int16_t h,
                           const uint8_t *bmp, uint16_t fg) {
    if (!bmp || w < 1 || h < 1) return;
    int32_t X0, Y0, X1, Y1; uint32_t skipL, skipT;
    if (!st7735_clipImage(x, y, w, h, _width, _height, X0, Y0, X1, Y1, skipL, skipT)) return;
    const uint32_t bpr = ((uint32_t)w + 7) >> 3;
    const uint8_t *src = bmp + skipT * bpr;
    startWrite();
    for (int32_t sy = Y0; sy <= Y1; sy++, src += bpr) {
        int32_t run = 0;
        for (int32_t sx = X0; sx <= X1 + 1; sx++) {
            bool on = false;
            if (sx <= X1) {
                uint32_t col = (uint32_t)(sx - x);
                on = (src[col >> 3] & (uint8_t)(0x80u >> (col & 7))) != 0;
            }
            if (on) run++;
            else if (run) {
                setAddrWindow((int16_t)(sx - run), (int16_t)sy, (int16_t)(sx - 1), (int16_t)sy);
                writeColor(fg, (uint32_t)run);
                run = 0;
            }
        }
    }
    endWrite();
}

void ST7735::drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h,
                        const uint8_t *bmp, uint16_t fg, uint16_t bg) {
    if (!bmp || w < 1 || h < 1) return;
    int32_t X0, Y0, X1, Y1; uint32_t skipL, skipT;
    if (!st7735_clipImage(x, y, w, h, _width, _height, X0, Y0, X1, Y1, skipL, skipT)) return;
    const uint32_t bpr = ((uint32_t)w + 7) >> 3;
    const uint8_t *src = bmp + skipT * bpr;
    const uint8_t fghi = (uint8_t)(fg >> 8), fglo = (uint8_t)fg;
    const uint8_t bghi = (uint8_t)(bg >> 8), bglo = (uint8_t)bg;
    uint8_t buf[ST7735_CHUNK * 2];
    startWrite();
    setAddrWindow((int16_t)X0, (int16_t)Y0, (int16_t)X1, (int16_t)Y1);
    for (int32_t sy = Y0; sy <= Y1; sy++, src += bpr) {
        for (int32_t sx = X0; sx <= X1; ) {
            uint32_t seg = (uint32_t)(X1 - sx + 1);
            if (seg > ST7735_CHUNK) seg = ST7735_CHUNK;
            for (uint32_t i = 0; i < seg; i++) {
                uint32_t col = (uint32_t)(sx + (int32_t)i - x);
                bool on = (ST7735_RD8(&src[col >> 3]) & (uint8_t)(0x80u >> (col & 7))) != 0;
                buf[2*i] = on ? fghi : bghi;
                buf[2*i+1] = on ? fglo : bglo;
            }
            st7735_spi_write(buf, seg * 2);
            sx += (int32_t)seg;
        }
    }
    endWrite();
}

void ST7735::drawBitmapRAM(int16_t x, int16_t y, int16_t w, int16_t h,
                           const uint8_t *bmp, uint16_t fg, uint16_t bg) {
    if (!bmp || w < 1 || h < 1) return;
    int32_t X0, Y0, X1, Y1; uint32_t skipL, skipT;
    if (!st7735_clipImage(x, y, w, h, _width, _height, X0, Y0, X1, Y1, skipL, skipT)) return;
    const uint32_t bpr = ((uint32_t)w + 7) >> 3;
    const uint8_t *src = bmp + skipT * bpr;
    const uint8_t fghi = (uint8_t)(fg >> 8), fglo = (uint8_t)fg;
    const uint8_t bghi = (uint8_t)(bg >> 8), bglo = (uint8_t)bg;
    uint8_t buf[ST7735_CHUNK * 2];
    startWrite();
    setAddrWindow((int16_t)X0, (int16_t)Y0, (int16_t)X1, (int16_t)Y1);
    for (int32_t sy = Y0; sy <= Y1; sy++, src += bpr) {
        for (int32_t sx = X0; sx <= X1; ) {
            uint32_t seg = (uint32_t)(X1 - sx + 1);
            if (seg > ST7735_CHUNK) seg = ST7735_CHUNK;
            for (uint32_t i = 0; i < seg; i++) {
                uint32_t col = (uint32_t)(sx + (int32_t)i - x);
                bool on = (src[col >> 3] & (uint8_t)(0x80u >> (col & 7))) != 0;
                buf[2*i] = on ? fghi : bghi;
                buf[2*i+1] = on ? fglo : bglo;
            }
            st7735_spi_write(buf, seg * 2);
            sx += (int32_t)seg;
        }
    }
    endWrite();
}

void ST7735::drawBitmapScaled(int16_t x, int16_t y, int16_t w, int16_t h,
                              const uint8_t *bmp, uint16_t fg, uint8_t scale, bool invert) {
    if (!bmp || w < 1 || h < 1) return;
    if (scale == 0) scale = 1;
    const uint32_t bpr = ((uint32_t)w + 7) >> 3;
    startWrite();
    for (int32_t row = 0; row < h; row++) {
        int32_t sy = (int32_t)y + row * scale, ey = sy + scale - 1;
        if (ey < 0 || sy >= (int32_t)_height) continue;
        if (sy < 0) sy = 0;
        if (ey >= (int32_t)_height) ey = (int32_t)_height - 1;
        const uint8_t *src = bmp + (uint32_t)row * bpr;
        int32_t run = 0, runStart = 0;
        for (int32_t col = 0; col <= w; col++) {
            bool on = false;
            if (col < w) {
                on = (ST7735_RD8(&src[col >> 3]) & (uint8_t)(0x80u >> (col & 7))) != 0;
                if (invert) on = !on;
            }
            if (on) { if (!run) runStart = col; run++; }
            else if (run) {
                int32_t sx = (int32_t)x + runStart * scale;
                int32_t ex = (int32_t)x + (runStart + run) * scale - 1;
                run = 0;
                if (ex < 0 || sx >= (int32_t)_width) continue;
                if (sx < 0) sx = 0;
                if (ex >= (int32_t)_width) ex = (int32_t)_width - 1;
                setAddrWindow((int16_t)sx, (int16_t)sy, (int16_t)ex, (int16_t)ey);
                writeColor(fg, (uint32_t)(ex - sx + 1) * (uint32_t)(ey - sy + 1));
            }
        }
    }
    endWrite();
}

/* ---------- Скролл ---------- */
void ST7735::setScrollArea(int16_t topFixed, int16_t scrollHeight, int16_t botFixed) {
    if (topFixed < 0) topFixed = 0;
    if (botFixed < 0) botFixed = 0;
    const int32_t screenHeight = (int32_t)_height;
    if ((int32_t)topFixed + botFixed > screenHeight) return;
    if (scrollHeight <= 0)
        scrollHeight = (int16_t)(screenHeight - topFixed - botFixed);
    if (scrollHeight <= 0 ||
        (int32_t)topFixed + scrollHeight + botFixed > screenHeight) return;
    startWrite();
    writeCommand(ST7735_VSCRDEF);
    writeData16((uint16_t)topFixed);
    writeData16((uint16_t)scrollHeight);
    writeData16((uint16_t)botFixed);
    endWrite();
}
void ST7735::scrollTo(int16_t offset) {
    startWrite();
    writeCommand(ST7735_VSCSAD);
    writeData16((uint16_t)offset);
    endWrite();
}

/* ---------- Управление ---------- */
void ST7735::invertDisplay(bool on) {
    startWrite(); writeCommand(on ? ST7735_INVON : ST7735_INVOFF); endWrite();
}
void ST7735::setDisplayOn(bool on) {
    startWrite(); writeCommand(on ? ST7735_DISPON : ST7735_DISPOFF); endWrite();
}
void ST7735::sleep(void) {
    setDisplayOn(false);
    startWrite(); writeCommand(ST7735_SLPIN); endWrite();
    ST7735_DELAY_MS(120);
}
void ST7735::wake(void) {
    startWrite(); writeCommand(ST7735_SLPOUT); endWrite();
    ST7735_DELAY_MS(120);
    setDisplayOn(true);
}

/* ---------- Текст ---------- */
/* Общий маппер Unicode → CP1251 для кодов >= 0x80 (Кириллица диапазоном
   0x410..0x44F, одиночные Ё/ё/Ѓ/ў/І/і, №, тире/минус, кавычки, многоточие).
   Непредставимые → '?'. Единая таблица для st7735_to_cp1251 (коды уже
   без UTF-8 префикса) и 2/3-байтных ветвей st7735_next_char — раньше
   она была продублирована в обеих функциях. */
static uint16_t st7735_uni2cp(uint16_t u) {
    if (u >= 0x410 && u <= 0x44F) return u - 0x410 + 0xC0;
    if (u == 0x401) return 0xA8;
    if (u == 0x451) return 0xB8;
    if (u == 0x40E) return 0xA1;
    if (u == 0x45E) return 0xA2;
    if (u == 0x0406) return 0xB2;
    if (u == 0x0456) return 0xB3;
    if (u == 0x2116) return 0xB9;
    if (u == 0x2013 || u == 0x2014 || u == 0x2212) return '-';
    if (u == 0x2018 || u == 0x2019) return '\'';
    if (u == 0x201C || u == 0x201D) return '"';
    if (u == 0x2026) return '.';
    if (u >= 0xA0 && u <= 0xBF) {           /* Latin-1: как в прежнем next_char */
        if (u == 0xA8 || u == 0xB8) return '?';
        return u;
    }
    return '?';
}

static uint16_t st7735_to_cp1251(uint16_t code) {
    if (code < 256) return code;
    return st7735_uni2cp(code);            /* для >= 0x100 ветвь 0xA0..0xBF недостижима */
}

static uint16_t st7735_glyph_index(const st7735_font_t *f, uint16_t c) {
    if (c >= f->first && c < f->first + f->count) return c - f->first;
    if (f->first2 && c >= f->first2 && c < f->first2 + f->count2)
        return f->count + (c - f->first2);
    return 0xFFFF;
}

static uint8_t st7735_font_bit(const st7735_font_t *f, const uint8_t *g,
                               uint8_t col, uint8_t row) {
    if (f->flags & 1) {
        if (col >= f->w) return 0;
        return (uint8_t)(ST7735_RD8(&g[(uint16_t)row * f->bpc + (col >> 3)]) >> (col & 7)) & 1;
    }
    if (row >= f->h) return 0;
    return (uint8_t)(ST7735_RD8(&g[(uint16_t)col * f->bpc + (row >> 3)]) >> (row & 7)) & 1;
}

static uint8_t st7735_scale(const st7735_font_t *f, uint8_t s) {
    if (s == 0) s = 1;
    uint16_t maxs = ST7735_TEXT_MAX_PX / ((uint16_t)f->w + 1);
    if (maxs == 0) maxs = 1;
    return (s > maxs) ? (uint8_t)maxs : s;
}

void ST7735::renderCharGI(int16_t x, int16_t y, uint16_t gi,
                          const st7735_font_t *f,
                          uint16_t fg, uint16_t bg, uint8_t scale, bool opaque) {
    if (!f || !f->data || f->w == 0 || f->h == 0) return;
    if ((uint16_t)f->w + 1 > ST7735_TEXT_MAX_PX) return;
    if (f->h > ST7735_TEXT_MAX_H) return;
    const uint8_t *g = f->data +
        (uint32_t)gi * ((f->flags & 1) ? (uint32_t)f->h * f->bpc : (uint32_t)f->w * f->bpc);
    uint8_t sc = st7735_scale(f, scale);
    int32_t gw = (int32_t)f->w * sc;
    int32_t cw = (int32_t)(f->w + 1) * sc;
    int32_t gh = (int32_t)f->h * sc;
    int32_t vis = opaque ? cw : gw;
    if ((int32_t)x + vis <= 0 || (int32_t)y + gh <= 0 ||
        x >= (int16_t)_width || y >= (int16_t)_height) return;

    uint16_t rowBits[ST7735_TEXT_MAX_H];
    const bool fast = (f->w <= 16);
    if (fast) {
    if (f->flags & 1) {  // row-major
        for (uint8_t row = 0; row < f->h; row++) {
            uint16_t bits = 0;
            for (uint8_t b = 0; b < f->bpc && (uint16_t)(b * 8) < f->w; b++)
                bits |= (uint16_t)((uint16_t)ST7735_RD8(&g[(uint16_t)row * f->bpc + b]) << (b * 8));
            rowBits[row] = bits;
           }
        } else {  // column-major
          for (uint8_t row = 0; row < f->h; row++) rowBits[row] = 0;
          for (uint8_t col = 0; col < f->w; col++) {
            for (uint8_t b = 0; b < f->bpc; b++) {
                uint8_t v = ST7735_RD8(&g[(uint16_t)col * f->bpc + b]);
                if (!v) continue;
                for (uint8_t r = 0; r < 8 && (uint16_t)(b * 8) + r < f->h; r++)
                    if (v & (uint8_t)(1u << r))
                        rowBits[b * 8 + r] |= (uint16_t)(1u << col);
              }
           }
        }
    }

    const uint8_t fghi = (uint8_t)(fg >> 8), fglo = (uint8_t)fg;
    const uint8_t bghi = (uint8_t)(bg >> 8), bglo = (uint8_t)bg;
    startWrite();
    if (opaque) {
        int32_t wx0 = (x < 0) ? 0 : x;
        int32_t wy0 = (y < 0) ? 0 : y;
        int32_t wx1 = ((int32_t)x + cw - 1 >= (int32_t)_width) ? (int32_t)_width - 1 : (int32_t)x + cw - 1;
        int32_t wy1 = ((int32_t)y + gh - 1 >= (int32_t)_height) ? (int32_t)_height - 1 : (int32_t)y + gh - 1;
        int32_t clipL = wx0 - x;
        uint16_t sendPix = (uint16_t)(wx1 - wx0 + 1);
        setAddrWindow((int16_t)wx0, (int16_t)wy0, (int16_t)wx1, (int16_t)wy1);
        uint16_t prevBits = 0; bool havePrev = false;
        for (uint8_t row = 0; row < f->h; row++) {
            int32_t syBase = (int32_t)y + (int32_t)row * sc;
            int32_t syTop = (syBase < wy0) ? wy0 : syBase;
            int32_t syBot = (syBase + sc - 1 > wy1) ? wy1 : syBase + sc - 1;
            if (syTop > syBot) continue;
            const uint16_t bits = fast ? rowBits[row] : 0;
            if (!(fast && havePrev && bits == prevBits)) {
                uint16_t n = 0;
                for (uint8_t col = 0; col <= f->w; col++) {
                    bool on = (col < f->w) &&
                              (fast ? ((bits >> col) & 1) != 0
                                    : st7735_font_bit(f, g, col, row) != 0);
                    uint8_t hi = on ? fghi : bghi, lo = on ? fglo : bglo;
                    for (uint8_t k = 0; k < sc; k++) { _charBuf[n++] = hi; _charBuf[n++] = lo; }
                }
                prevBits = bits; havePrev = fast;
            }
            int32_t nRep = syBot - syTop + 1;
            while (nRep-- > 0)
                st7735_spi_write(_charBuf + clipL * 2, (uint32_t)sendPix * 2);
        }
    } else {
        for (uint8_t row = 0; row < f->h; row++) {
            int32_t syTop = (int32_t)y + (int32_t)row * sc;
            int32_t syBot = syTop + sc - 1;
            if (syTop < 0) syTop = 0;
            if (syBot >= (int32_t)_height) syBot = (int32_t)_height - 1;
            if (syTop > syBot) continue;
            const uint16_t bits = fast ? rowBits[row] : 0;
            int32_t run = 0, runStart = 0;
            for (uint8_t col = 0; col <= f->w; col++) {
                bool on = (col < f->w) &&
                          (fast ? ((bits >> col) & 1) != 0
                                : st7735_font_bit(f, g, col, row) != 0);
                if (on) { if (!run) runStart = col; run++; }
                else if (run) {
                    int32_t sx = (int32_t)x + runStart * sc;
                    int32_t ex = (int32_t)x + (int32_t)(runStart + run) * sc - 1;
                    run = 0;
                    if (ex < 0 || sx >= (int32_t)_width) continue;
                    if (sx < 0) sx = 0;
                    if (ex >= (int32_t)_width) ex = (int32_t)_width - 1;
                    setAddrWindow((int16_t)sx, (int16_t)syTop, (int16_t)ex, (int16_t)syBot);
                    writeColor(fg, (uint32_t)(ex - sx + 1) * (uint32_t)(syBot - syTop + 1));
                }
            }
        }
    }
    endWrite();
}

static uint16_t st7735_next_char(const char *&p) {
    uint8_t c = (uint8_t)*p++;
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0) {
        uint8_t c2 = (uint8_t)*p;
        if (c2 && (c2 & 0xC0) == 0x80) {
            ++p;
            return st7735_uni2cp(((uint16_t)(c & 0x1F) << 6) | (c2 & 0x3F));
        }
        return c;
    }
    if ((c & 0xF0) == 0xE0) {
        uint8_t c2 = (uint8_t)p[0];
        if (c2 && (c2 & 0xC0) == 0x80) {
            uint8_t c3 = (uint8_t)p[1];
            if (c3 && (c3 & 0xC0) == 0x80) {
                p += 2;
                return st7735_uni2cp(((uint16_t)(c & 0x0F) << 12) |
                                     ((uint16_t)(c2 & 0x3F) << 6) | (c3 & 0x3F));
            }
        }
        return c;
    }
    if ((c & 0xF8) == 0xF0) {
        uint8_t c2 = (uint8_t)p[0];
        if (c2 && (c2 & 0xC0) == 0x80) {
            uint8_t c3 = (uint8_t)p[1];
            if (c3 && (c3 & 0xC0) == 0x80) {
                uint8_t c4 = (uint8_t)p[2];
                if (c4 && (c4 & 0xC0) == 0x80) {
                    p += 3;
                    return '?';
                }
            }
        }
        return c;
    }
    return c;
}

void ST7735::setFont(const st7735_font_t *f) {
    if (f && f->data
        && f->w > 0 && (uint16_t)f->w + 1 <= ST7735_TEXT_MAX_PX
        && f->h > 0 && f->h <= ST7735_TEXT_MAX_H
        && ((f->flags & 1)
             ? f->bpc >= (uint8_t)((f->w + 7) / 8)
             : f->bpc >= (uint8_t)((f->h + 7) / 8))) {
        _font = f;
#if ST7735_ENABLE_TERMINAL
        if (_termOn) setTerminal(_termX, _termY, _termW, _termH);
#endif
    }
}

void ST7735::setTextScale(uint8_t s) {
    _textScale = s ? s : 1;
#if ST7735_ENABLE_TERMINAL
    if (_termOn) setTerminal(_termX, _termY, _termW, _termH);
#endif
}
void ST7735::setTextColor(uint16_t fg) { _textFg = fg; _textBgValid = false; }
void ST7735::setTextColor(uint16_t fg, uint16_t bg) { _textFg = fg; _textBg = bg; _textBgValid = true; }

uint16_t ST7735::drawChar(int16_t x, int16_t y, uint16_t code,
                          uint16_t fg, uint16_t bg, uint8_t scale) {
    const st7735_font_t *f = _font;
    if (!f || f->w == 0 || (uint16_t)f->w + 1 > ST7735_TEXT_MAX_PX
        || f->h == 0 || f->h > ST7735_TEXT_MAX_H) return 0;
    scale = st7735_scale(f, scale);
    uint16_t pitch = (uint16_t)(f->w + 1) * scale;
    uint16_t c = st7735_to_cp1251(code);
    uint16_t gi = st7735_glyph_index(f, c);
    if (gi != 0xFFFF) renderCharGI(x, y, gi, f, fg, bg, scale, true);
    else fillRect(x, y, (int16_t)pitch, (int16_t)(f->h * scale), bg);
    return pitch;
}

uint16_t ST7735::drawChar(int16_t x, int16_t y, uint16_t code,
                          uint16_t fg, uint8_t scale) {
    const st7735_font_t *f = _font;
    if (!f || f->w == 0 || (uint16_t)f->w + 1 > ST7735_TEXT_MAX_PX
        || f->h == 0 || f->h > ST7735_TEXT_MAX_H) return 0;
    scale = st7735_scale(f, scale);
    uint16_t pitch = (uint16_t)(f->w + 1) * scale;
    uint16_t c = st7735_to_cp1251(code);
    uint16_t gi = st7735_glyph_index(f, c);
    if (gi != 0xFFFF) renderCharGI(x, y, gi, f, fg, 0, scale, false);
    return pitch;
}

void ST7735::drawString(const char *s, int16_t x, int16_t y,
                        uint16_t fg, uint16_t bg, uint8_t scale) {
    const st7735_font_t *f = _font;
    if (!f || !s) return;
    scale = st7735_scale(f, scale);
    uint16_t pitch = (uint16_t)(f->w + 1) * scale;
    uint16_t lineH = (uint16_t)(f->h + 1) * scale;
    uint16_t gh = (uint16_t)f->h * scale;
    int16_t cx = x, cy = y;
    const char *p = s;
    startWrite();
    while (*p) {
        uint16_t ch = st7735_next_char(p);
        if (ch == '\n') { cx = x; cy += (int16_t)lineH; continue; }
        if (ch == '\r') { cx = x; continue; }
        if (cx + (int16_t)f->w * scale > (int16_t)_width) {
            if (!_wrap) break;
            cx = x; cy += (int16_t)lineH;
        }
        if (cy + (int16_t)gh > (int16_t)_height) break;
        drawChar(cx, cy, ch, fg, bg, scale);
        cx += (int16_t)pitch;
    }
    endWrite();
}

void ST7735::printBase(long n, uint8_t base) {
    if (base == 0) base = 10;
    if (base < 2) base = 2;
    if (base > 36) base = 36;
    char b[sizeof(long) * 8 + 2];
    char *p = b + sizeof(b) - 1;
    *p = 0;
    unsigned long u;
    bool negative = false;
    if (n < 0 && base == 10) {
        negative = true;
        u = (unsigned long)(-(n + 1)) + 1UL;
    } else {
        u = (unsigned long)n;
    }
    do {
        unsigned char d = (unsigned char)(u % base);
        *--p = (char)((d < 10) ? ('0' + d) : ('A' + d - 10));
        u /= base;
    } while (u);
    if (negative) *--p = '-';
    print(p);
}

void ST7735::printUnsignedBase(unsigned long u, uint8_t base) {
    if (base == 0) base = 10;
    if (base < 2) base = 2;
    if (base > 36) base = 36;
    char b[sizeof(unsigned long) * 8 + 1];
    char *p = b + sizeof(b) - 1;
    *p = 0;
    do {
        unsigned char d = (unsigned char)(u % base);
        *--p = (char)((d < 10) ? ('0' + d) : ('A' + d - 10));
        u /= base;
    } while (u);
    print(p);
}

void ST7735::print(const char *s) {
    if (!s) return;
#if ST7735_ENABLE_TERMINAL
    if (_termOn) {
        startWrite();
        const char *p = s;
        while (*p) termPutChar(st7735_next_char(p));
        endWrite();
        return;
    }
#endif
    const st7735_font_t *f = _font;
    if (!f) return;
    uint8_t sc = st7735_scale(f, _textScale);
    uint16_t pitch = (uint16_t)(f->w + 1) * sc;
    uint16_t lineH = (uint16_t)(f->h + 1) * sc;
    const char *p = s;
    startWrite();
    while (*p) {
        uint16_t ch = st7735_next_char(p);
        if (ch == '\n') {
            _cx = 0; _cy += (int16_t)lineH;
            if (_cy + (int16_t)lineH > (int16_t)_height) _cy = 0;
            continue;
        }
        if (ch == '\r') { _cx = 0; continue; }
        if (_cx + (int16_t)f->w * sc > (int16_t)_width) {
            if (!_wrap) break;
            _cx = 0; _cy += (int16_t)lineH;
            if (_cy + (int16_t)lineH > (int16_t)_height) _cy = 0;
        }
        if (_textBgValid) drawChar(_cx, _cy, ch, _textFg, _textBg, sc);
        else drawChar(_cx, _cy, ch, _textFg, sc);
        _cx += (int16_t)pitch;
    }
    endWrite();
}

void ST7735::putStr5x7(uint8_t scale, uint16_t x, uint16_t y,
                       const char *str, uint16_t color, uint16_t bgcolor) {
    const st7735_font_t *saved = _font;
    _font = &font5x7;
    drawString(str, (int16_t)x, (int16_t)y, color, bgcolor, scale);
    _font = saved;
}

void ST7735::print(unsigned long n) {
    char b[11]; char *p = b + 10;
    *p = 0;
    do { *--p = (char)('0' + n % 10); n /= 10; } while (n);
    print(p);
}

void ST7735::print(long n) {
    startWrite();
    if (n < 0) {
        print("-");
        print((unsigned long)(-(n + 1)) + 1UL);
    } else {
        print((unsigned long)n);
    }
    endWrite();
}

void ST7735::print(double d, uint8_t digits) {
    char buf[24];
    st7735_fmtDouble(d, digits, buf, sizeof(buf));
    print(buf);
}

const char *ST7735::countLine(const char *p, size_t *out_len) {
    size_t n = 0;
    while (*p) {
        uint16_t c = st7735_next_char(p);
        if (c == '\n' || c == '\r') break;
        n++;
    }
    *out_len = n;
    return p;
}

void ST7735::drawChangedString(int16_t x, int16_t y,
                               const char *new_str, const char *prev_str,
                               uint16_t fg, uint16_t bg, uint8_t scale) {
    const st7735_font_t *f = _font;
    if (!f || !new_str) return;
    if (!prev_str || !prev_str[0]) {
        drawString(new_str, x, y, fg, bg, scale);
        return;
    }
    scale = st7735_scale(f, scale);
    const uint16_t pitch = (uint16_t)(f->w + 1) * scale;
    const uint16_t gh = (uint16_t)f->h * scale;
    if (!pitch) return;
    size_t new_len, prev_len;
    const char *pNew = countLine(new_str, &new_len);
    const char *pPrev = countLine(prev_str, &prev_len);
    if (new_len == 0 && prev_len == 0) return;
    if (new_len == prev_len) {
        size_t bytes = (size_t)(pNew - new_str);
        if (bytes == (size_t)(pPrev - prev_str) &&
            memcmp(new_str, prev_str, bytes) == 0) return;
    }
    const char *pn = new_str, *pp = prev_str;
    const size_t max_len = (new_len > prev_len) ? new_len : prev_len;
    int32_t cx = x;
    startWrite();
    for (size_t i = 0; i < max_len; i++, cx += pitch) {
        if (cx >= (int32_t)_width) break;
        const uint16_t new_ch = (i < new_len) ? st7735_next_char(pn) : (uint16_t)' ';
        const uint16_t prev_ch = (i < prev_len) ? st7735_next_char(pp) : (uint16_t)' ';
        if (new_ch == prev_ch) continue;
        if (i >= new_len) {
            fillRect((int16_t)cx, y,
                     (int16_t)((int32_t)(prev_len - i) * pitch), (int16_t)gh, bg);
            break;
        }
        drawChar((int16_t)cx, y, new_ch, fg, bg, scale);
    }
    endWrite();
}

#if ST7735_ENABLE_PRINTF
#include <stdio.h>
#include <stdarg.h>
void ST7735::printf(const char *fmt, ...) {
    char buf[ST7735_CHUNK];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    print(buf);
}
#endif

#if defined(ST7735_PLAT_ARDUINO)
static uint8_t st7735_rd_cont(const uint8_t *p) {
    uint8_t b = ST7735_RD8(p);
    return ((b & 0xC0) == 0x80) ? b : 0;
}
void ST7735::print(const __FlashStringHelper *ifs) {
    const uint8_t *p = (const uint8_t *)ifs;
    startWrite();
    for (;;) {
        uint8_t c = ST7735_RD8(p++);
        if (!c) { endWrite(); return; }
        char buf[4];
        buf[0] = (char)c;
        uint8_t n = 1;
        if ((c & 0xE0) == 0xC0) {
            uint8_t c2 = st7735_rd_cont(p);
            if (c2) { p++; buf[1] = (char)c2; n = 2; }
        } else if ((c & 0xF0) == 0xE0) {
            uint8_t c2 = st7735_rd_cont(p);
            if (c2) {
                uint8_t c3 = st7735_rd_cont(p + 1);
                if (c3) { p += 2; buf[1] = (char)c2; buf[2] = (char)c3; n = 3; }
            }
        } else if ((c & 0xF8) == 0xF0) {
            if (st7735_rd_cont(p) && st7735_rd_cont(p + 1) && st7735_rd_cont(p + 2)) {
                p += 3;
                print("?");
                continue;
            }
        }
        buf[n] = 0;
        print(buf);
    }
}
#endif

uint16_t ST7735::textWidth(const char *s) const { return textWidth(s, _textScale); }
uint16_t ST7735::textWidth(const char *s, uint8_t scale) const {
    const st7735_font_t *f = _font;
    if (!f || !s || !*s) return 0;
    scale = st7735_scale(f, scale);
    size_t n = 0;
    countLine(s, &n);
    n &= 0xFFFF;                           /* семантика прежнего uint16_t-счётчика (заворот) */
    if (!n) return 0;
    uint32_t w = ((uint32_t)n * f->w + (uint32_t)(n - 1)) * scale;
    return (w > 65535U) ? 65535U : (uint16_t)w;
}
uint16_t ST7735::textHeight(uint8_t scale) const {
    const st7735_font_t *f = _font;
    if (!f) return 0;
    return (uint16_t)f->h * st7735_scale(f, scale ? scale : _textScale);
}
uint16_t ST7735::lineHeight(uint8_t scale) const {
    const st7735_font_t *f = _font;
    if (!f) return 0;
    return (uint16_t)(f->h + 1) * st7735_scale(f, scale ? scale : _textScale);
}

void ST7735::drawStringAligned(const char *s, int16_t x, int16_t y, int16_t w,
                               uint8_t align, uint16_t fg, uint16_t bg, uint8_t scale) {
    const st7735_font_t *f = _font;
    if (!f || !s || w <= 0) return;
    scale = st7735_scale(f, scale);
    int32_t cw = s ? (int32_t)textWidth(s, scale) : 0;
    int32_t off = 0;
    if (cw < w) {
        if (align == ST7735_ALIGN_CENTER) off = (w - cw) / 2;
        else if (align == ST7735_ALIGN_RIGHT) off = w - cw;
    }
    const int16_t h = (int16_t)(f->h * scale);
    const int32_t xEnd = (int32_t)x + w;
    const int32_t glyphW = (int32_t)f->w * scale;
    const int32_t pitch = glyphW + (int32_t)scale;
    int32_t cx = (int32_t)x + off;
    startWrite();
    if (off > 0) fillRect(x, y, (int16_t)off, h, bg);
    const char *p = s;
    while (p && cx < xEnd) {
        uint16_t ch = st7735_next_char(p);
        if (ch == '\n' || ch == '\r') break;
        if (cx + glyphW > xEnd) break;
        if (cx + pitch > xEnd) {
            fillRect((int16_t)cx, y, (int16_t)glyphW, h, bg);
            drawChar((int16_t)cx, y, ch, fg, scale);
        } else {
            drawChar((int16_t)cx, y, ch, fg, bg, scale);
        }
        cx += pitch;
    }
    int32_t fillStart = (cx > xEnd) ? (cx - (int32_t)scale) : cx;
    if (fillStart < xEnd)
        fillRect((int16_t)fillStart, y, (int16_t)(xEnd - fillStart), h, bg);
    endWrite();
}

/* ---------- Терминал ---------- */
#if ST7735_ENABLE_TERMINAL
void ST7735::setTerminal(int16_t x, int16_t y, int16_t w, int16_t h) {
    if (w <= 0 || h <= 0) { _termOn = false; return; }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if ((int32_t)x + w > (int32_t)_width)  w = (int16_t)((int32_t)_width - x);
    if ((int32_t)y + h > (int32_t)_height) h = (int16_t)((int32_t)_height - y);
    if (w <= 0 || h <= 0) { _termOn = false; return; }
    _termX = x; _termY = y; _termW = w; _termH = h;
    _termOn = true;
    termClear();
    if (_termHwReq) termHwActivate();
}

void ST7735::termClear(void) {
    memset(_termBuf, 0, sizeof(_termBuf));
    _termRow = 0; _termCol = 0;
    if (_termOn) {
        if (_termHwOn) termHwReset();
        fillRect(_termX, _termY, _termW, _termH, _termBg);
    }
}

void ST7735::termRedraw(void) {
    const st7735_font_t *f = _font;
    if (!f) return;
    uint8_t sc = st7735_scale(f, _textScale);
    uint16_t pitch = (uint16_t)(f->w + 1) * sc;
    uint16_t lineH = (uint16_t)(f->h + 1) * sc;
    uint16_t rows = (uint16_t)_termH / lineH;
    if (rows == 0) return;
    if (rows > ST7735_TERM_ROWS) rows = ST7735_TERM_ROWS;
    uint16_t cols = (uint16_t)_termW / pitch;
    if (cols > ST7735_TERM_COLS - 1) cols = ST7735_TERM_COLS - 1;
    if (_termHwOn) termHwReset();
    startWrite();
    for (uint16_t r = 0; r < rows; r++) {
        int16_t y = _termY + (int16_t)(r * lineH);
        uint16_t c = 0;
        for (; c < cols && _termBuf[r][c]; c++)
            drawChar(_termX + (int16_t)(c * pitch), y, _termBuf[r][c], _textFg, _termBg, sc);
        int16_t xe = _termX + (int16_t)(c * pitch);
        int16_t wt = _termX + _termW - xe;
        if (wt > 0) fillRect(xe, y, wt, (int16_t)(f->h * sc), _termBg);
    }
    endWrite();
}

/* termScroll: memmove вместо цикла memcpy */
void ST7735::termScroll(uint16_t rows) {
    if (rows > ST7735_TERM_ROWS) rows = ST7735_TERM_ROWS;
    if (rows == 0) return;
    memmove(_termBuf[0], _termBuf[1], (uint32_t)(rows - 1) * ST7735_TERM_COLS);
    memset(_termBuf[rows - 1], 0, ST7735_TERM_COLS);

    const st7735_font_t *f = _font;
    if (_termHwOn && f) {
        uint8_t sc = st7735_scale(f, _textScale);
        uint16_t lineH = (uint16_t)(f->h + 1) * sc;
        if (lineH == _termHwLineH && rows > 0 &&
            (uint32_t)rows * lineH == (uint32_t)_termVsa) {
            uint32_t off = (uint32_t)_termVspOff + _termVsa - lineH;
            _termVspOff = (uint16_t)(off % _termVsa);
            startWrite();
            scrollTo((int16_t)(_termTfa + (int16_t)_termVspOff));
            int16_t y = (int16_t)termHwRowLine((uint16_t)(rows - 1), rows, lineH);
            fillRect(_termX, y, _termW, (int16_t)lineH, _termBg);
            endWrite();
            return;
        }
        _termHwOn = false;
    }
    startWrite();
    termRedraw();
    endWrite();
}

bool ST7735::termHwActivate(void) {
    _termHwOn = false;
    if (!_termOn || !_font) return false;
    const st7735_font_t *f = _font;
    uint8_t sc = st7735_scale(f, _textScale);
    uint16_t lineH = (uint16_t)(f->h + 1) * sc;
    uint16_t rows = (uint16_t)_termH / lineH;
    if (lineH == 0 || rows == 0) return false;
    if (rows > ST7735_TERM_ROWS) return false;
    if ((uint32_t)rows * lineH != (uint32_t)_termH) return false;
    if (_rotation != 0) return false;
    if (_termX != 0 || _termW != (int16_t)_width) return false;
    int32_t tfa = (int32_t)_yoff + _height - _termH - _termY;
    if (tfa < 0) return false;
    int32_t sum = tfa + _termH;
    if (sum > (int32_t)_height) return false;
    setScrollArea((int16_t)tfa, _termH, (int16_t)((int32_t)_height - sum));
    _termTfa = (int16_t)tfa;
    _termVsa = (uint16_t)_termH;
    _termVspOff = 0;
    _termHwLineH = lineH;
    _termHwOn = true;
    return true;
}

void ST7735::termHwReset(void) {
    scrollTo(_termTfa);
    _termVspOff = 0;
}

uint16_t ST7735::termHwRowLine(uint16_t r, uint16_t rows, uint16_t lineH) const {
    (void)rows;
    int32_t k = (int32_t)_termVspOff + (int32_t)_termVsa - 1
                - (int32_t)r * lineH;
    k %= (int32_t)_termVsa;
    if (k < 0) k += _termVsa;
    return (uint16_t)((int32_t)_termTfa + k);
}

void ST7735::termHwScroll(bool on) {
    _termHwReq = on;
    if (!on) {
        if (_termHwOn) {
            termHwReset();
            _termHwOn = false;
            termRedraw();
        }
        return;
    }
    if (_termOn) termHwActivate();
}

void ST7735::termPutChar(uint16_t ch) {
    const st7735_font_t *f = _font;
    if (!f) return;
    uint8_t sc = st7735_scale(f, _textScale);
    uint16_t pitch = (uint16_t)(f->w + 1) * sc;
    uint16_t lineH = (uint16_t)(f->h + 1) * sc;
    uint16_t cols = (uint16_t)_termW / pitch;
    uint16_t rows = (uint16_t)_termH / lineH;
    if (cols == 0 || rows == 0) return;
    if (cols > ST7735_TERM_COLS - 1) cols = ST7735_TERM_COLS - 1;
    if (rows > ST7735_TERM_ROWS) rows = ST7735_TERM_ROWS;
    if (_termRow >= rows) _termRow = (uint8_t)(rows - 1);
    if (ch == '\r') { _termCol = 0; return; }
    if (ch == '\n') {
        _termCol = 0;
        if ((uint16_t)_termRow + 1 >= rows) termScroll(rows); else _termRow++;
        return;
    }
    if (_termCol >= cols) {
        _termCol = 0;
        if ((uint16_t)_termRow + 1 >= rows) termScroll(rows); else _termRow++;
    }
    _termBuf[_termRow][_termCol] = (uint8_t)ch;
    int16_t dy = _termY + (int16_t)(_termRow * lineH);
    if (_termHwOn)
        dy = (int16_t)termHwRowLine(_termRow, rows, lineH);
    drawChar(_termX + (int16_t)(_termCol * pitch), dy, ch, _textFg, _termBg, sc);
    _termCol++;
}
#endif

void ST7735::clear(uint16_t color) {
#if ST7735_ENABLE_TERMINAL
    if (_termOn) {
        _termBg = color;
        setTerminal(_termX, _termY, _termW, _termH);
        setCursor(0, 0);
        return;
    }
#endif
    fillScreen(color);
    setCursor(0, 0);
}