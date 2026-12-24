// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// ProUI layout retains its six logical menu rows and established encoder/selection
// state machine. Main screen, status text and individual instruments have separate
// viewports. These helpers have no Marlin or hardware dependencies (host tested).
namespace aquila_land {
  constexpr uint16_t W=480, H=272, MainW=272, Split=354, Footer=251;
  constexpr uint16_t small(const uint16_t n) { return uint32_t(n) * Footer / Split; }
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
  // Largest native pixels of each icon across the five Aquila resource variants
  // included with the release. Sending controller-side bitmaps cannot scale them.
  struct Extent { uint16_t w,h; };
  inline Extent iconSize(uint8_t id) {
    if (!id) return {130,26};
    if (id<=8 || id==90 || id==91 || id==93 || id==94) return {110,100};
    if (id==15 || id==16) return {24,24};
    if (id>=17 && id<=24) return {80,100};
    if (id==25) return {242,20};
    if (id==41) return {20,21};
    if (id==77) return {14,52};
    if (id>=78 && id<=81) return {73,66};
    if (id>=82 && id<=89) return {100,38};
    return {20,20};
  }
  inline bool fitIcon(Point &p, Extent e, bool native) {
    if (p.region==Invalid || p.x>=W || p.y>=H) return false;
    const bool left = !native && p.region==Main;
    const uint16_t right=left?MainW:W, bottom=(native || p.region==Status)?H:Footer;
    const uint16_t top=(!native && p.region==Status)?Footer:0;
    if (!e.w || !e.h || e.w>right || e.h>bottom-top) return false;
    if (p.x>right-e.w) p.x=right-e.w;
    if (p.y>bottom-e.h) p.y=bottom-e.h;
    return true;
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
