// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>

// ProUI layout retains its six logical menu rows and established encoder/selection
// state machine. Main screen, status text and individual instruments have separate
// viewports. These helpers have no Marlin or hardware dependencies (host tested).
namespace aquila_land {
  constexpr uint16_t W=480, H=272, MainW=272, Split=354, Footer=251;
  // Keep six menu rows integer-translatable: a 53-unit row is exactly 38 native
  // pixels at every phase; the title and the spare band are separate regions.
  constexpr uint16_t small(const uint16_t n) {
    return n < 30 ? uint32_t(n)*21/30 : n <= 348 ? 21+uint32_t(n-30)*38/53 : n < Split ? 249+(n-348)/3 : uint32_t(n)*Footer/Split;
  }
  static_assert(small(29)==20 && small(30)==21 && small(348)==249 && small(353)==250, "Landscape native grid drift");
  struct ClockCell {
    char previous[16];
    bool change(char (&value)[16], const bool force) {
      if (!force && !strcmp(value, previous)) return false;
      const size_t oldlen = strlen(previous), len = strlen(value);
      memcpy(previous, value, len+1);
      // Background text overwrites its own cells: erase surplus digits when an
      // estimate drops from a days-format string to an hours/minutes string.
      if (len < oldlen) { memset(value+len, ' ', oldlen-len); value[oldlen]='\0'; }
      return true;
    }
  };
  enum Region : uint8_t { Main, Status, Nozzle, Bed, Feed, Flow, Fan, Offset, X, Y, Z, Invalid };
  struct Point { uint16_t x, y; Region region; };
  inline Point map(uint16_t x, uint16_t y, bool preview=false) {
    if (x > 272 || y > 479) return {0,0,Invalid};
    if (y < Split) return {x > 271 ? uint16_t(271) : x, small(y), Main};
    if (y < 375) return {uint16_t((x > 271 ? 271 : x)+104), uint16_t(Footer+(y-Split)), Status};
    Region r; uint16_t x0, y0;
    if (y >= 450) {
      if (x < 91)      { r=X; x0=0; }
      else if (x<176)  { r=Y; x0=85; }
      else             { r=Z; x0=170; }
      y0=454;
    } else {
      bool second=y>=408;
      if (x < 110)      { r=second?Bed:Nozzle; x0=0; }
      else if (x < 187) { r=second?Flow:Feed; x0=104; }
      else              { r=second?Offset:Fan; x0=178; }
      y0=second?416:383;
    }
    if (preview && r!=Nozzle && r!=Bed) return {0,0,Invalid};
    const int py=(preview ? 201 : 6) + int(r-Nozzle)*(preview?24:27) + int(y)-y0;
    const int px=352+int(x)-x0;
    if (px<272 || px>=W || py<0 || py>=Footer) return {0,0,Invalid};
    return {uint16_t(px),uint16_t(py),r};
  }
  constexpr uint8_t fontWidth(uint8_t id) { return id<6 ? 6+2*id : id<10 ? 4*id-4 : 8; }
  // Main geometry is compressed vertically. Select the nearest readable hardware
  // font, not rotated text and not framebuffer resampling.
  constexpr uint8_t mainFont(uint8_t id) { return id<2 ? 0 : id<5 ? id-1 : id<7 ? id-2 : id-3; }
  extern bool raw, thumbnail, fatal;
  struct Physical {
    bool prior;
    Physical():prior(raw){raw=true;}
    ~Physical(){raw=prior;}
  };
}
