// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
// Voxelab-64/DWIN_SET f90bc2874cb0d8b53aa188365e790d90a8c2d15f.
// This is a whitelist, not a ProUI resource-number translation or a new DWIN_SET.
// See also Voxelab-64/Aquila 4027ad9, dwin.cpp ICON_Print/Control/SetUp etc.
namespace aquila_stock {
  struct Size { uint8_t w,h; };
  constexpr Size size(const uint8_t lib, const uint8_t id) {
    return lib==3 && (id==3 || id==4 || id==7 || id==8) ? Size{140,90}
         : lib!=9 ? Size{0,0}
         : id==0 ? Size{100,66}
         : id==5 || id==6 ? Size{140,90}
         : id>=9 && id<=12 ? Size{24,24}
         : id>=13 && id<=20 ? Size{70,70}
         : id==25 || id==26 ? Size{7,12} : Size{0,0};
  }
  constexpr uint16_t paper=0xffff, ink=0x0000, line=0xc618, red=0xc084;
}
