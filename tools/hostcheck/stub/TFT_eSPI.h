#pragma once
/* TFT_eSPI stub — enough of the API for the display block in gpsdo_tasks.cpp
 * to COMPILE. It draws nothing and it is not a renderer.
 *
 * WHY IT EXISTS. The display code is one of the largest and most-edited parts
 * of this firmware and, until this stub, NO check compiled a single line of it:
 * every TFT switch was off in hostcheck because the vendor library is not in
 * the tree. A header-bar arithmetic error that clipped a glyph reached the
 * bench that way. This does not catch a clipped glyph — nothing but the panel
 * can — but it does catch the class of error the maintainer actually makes
 * here: a typo, a wrong type, a datum constant that does not exist, a helper
 * declared after its use.
 *
 * Widths are deliberately CRUDE (a fixed pitch per font size). Anything that
 * depends on the real glyph metrics must ask textWidth() at run time on the
 * board rather than assume a number here — which is exactly what the header's
 * CPU field now does. */
#include <stdint.h>
#include <stddef.h>

#define TFT_BLACK 0x0000
#define TFT_WHITE 0xFFFF

#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define ML_DATUM 3
#define MC_DATUM 4
#define MR_DATUM 5
#define BL_DATUM 6
#define BC_DATUM 7
#define BR_DATUM 8

typedef struct { uint8_t yAdvance; } GFXfont;
extern const GFXfont FreeSans9pt7b, FreeSans12pt7b, FreeSansBold9pt7b,
                     FreeSansBold12pt7b, FreeSansBold18pt7b, FreeSansBold24pt7b,
                     FreeMono9pt7b, FreeMono12pt7b, FreeMonoBold12pt7b,
                     FreeMonoBold18pt7b, FreeMonoBold24pt7b;

class TFT_eSPI {
public:
  TFT_eSPI(int = 0, int = 0) {}
  void init(){} void setRotation(uint8_t){} void fillScreen(uint32_t){}
  void fillRect(int32_t,int32_t,int32_t,int32_t,uint32_t){}
  void drawLine(int32_t,int32_t,int32_t,int32_t,uint32_t){}
  void drawFastHLine(int32_t,int32_t,int32_t,uint32_t){}
  void drawFastVLine(int32_t,int32_t,int32_t,uint32_t){}
  void setTextColor(uint16_t,uint16_t){} void setTextColor(uint16_t){}
  void setBitmapColor(uint16_t,uint16_t){}
  void setTextDatum(uint8_t){} void setTextPadding(uint16_t){}
  void setTextFont(uint8_t f){ textfont = f; gfx = 0; }
  void setTextSize(uint8_t s){ textsize = s ? s : 1; }
  void setFreeFont(const GFXfont *f){ gfx = f; }
  /* One pitch per face is enough for a compile check; see the header note. */
  int16_t textWidth(const char *s) const {
    int n = 0; while (s && s[n]) n++;
    int pitch = gfx ? 10 : 6;
    return (int16_t)(n * pitch * textsize);
  }
  int16_t drawString(const char *, int32_t, int32_t){ return 0; }
  int32_t width() const { return 480; }
  int32_t height() const { return 320; }
protected:
  const GFXfont *gfx = 0;
  uint8_t textfont = 1, textsize = 1;
};

class TFT_eSprite : public TFT_eSPI {
public:
  TFT_eSprite(TFT_eSPI *){}
  void *createSprite(int16_t,int16_t){ return (void *)1; }
  void  deleteSprite(){}
  void  setColorDepth(int8_t){}
  void  createPalette(const uint16_t *, uint8_t = 16){}
  void  fillSprite(uint32_t){}
  void  pushSprite(int32_t,int32_t){}
};
