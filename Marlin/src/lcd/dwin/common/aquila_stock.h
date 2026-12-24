// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
// Voxelab-64/DWIN_SET f90bc2874cb0d8b53aa188365e790d90a8c2d15f.
// This is a whitelist, not a ProUI resource-number translation or a new DWIN_SET.
// See also Voxelab-64/Aquila 4027ad9, dwin.cpp ICON_Print/Control/SetUp etc.
namespace aquila_stock {
  struct Size { uint8_t w,h; };
  constexpr Size size(const uint8_t lib, const uint8_t id) {
    return lib==3 && (id==3 || id==4 || id==7 || id==8 || id==11 || id==12 || id==15 || id==16) ? Size{140,90}
         : lib!=9 ? Size{0,0}
         : id==0 ? Size{100,66}
         : id==5 || id==6 ? Size{140,90}
         : id>=9 && id<=12 ? Size{24,24}
         : id>=13 && id<=20 ? Size{70,70}
         : id==25 || id==26 ? Size{7,12} : Size{0,0};
  }
  constexpr uint16_t paper=0xffff, ink=0x0000, line=0xc618, red=0xc084;
}

// DEFAULT=0. Enable only in the paired, separate optional resource-pack build.
// The default never reads these baked-white image resources or needs a screen update.
#ifndef AQUILA_PURPLE_PANEL_ICONS
  #define AQUILA_PURPLE_PANEL_ICONS 0
#endif
namespace aquila_purple {
  constexpr uint16_t rgb(const uint32_t x) { return ((x>>8)&0xf800)|((x>>5)&0x7e0)|((x>>3)&31); }
  constexpr uint16_t canvas=rgb(0x12101c),raised=rgb(0x29243b),edge=rgb(0x645777),
    title=rgb(0x3b2b59),ink=rgb(0xf2eff9),lilac=rgb(0xd7b8ff),accent=rgb(0xbc97f7),
    edit=rgb(0x483663),amber=rgb(0xffc46a),alarm=rgb(0x802c39),fatal_mark=rgb(0xff838c);
  void glyph(uint8_t id,uint16_t x,uint16_t y,uint16_t fg);
  void clearTiles();
}
