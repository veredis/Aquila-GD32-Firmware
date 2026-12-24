/**
 * Marlin 3D Printer Firmware
 * Copyright (c) 2021 MarlinFirmware [https://github.com/MarlinFirmware/Marlin]
 *
 * Based on Sprinter and grbl.
 * Copyright (c) 2011 Camiel Gubbels / Erik van der Zalm
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 */
#include "../../../inc/MarlinConfigPre.h"

#if HAS_DWIN_E3V2 || IS_DWIN_MARLINUI

#include "dwin_api.h"
#include "dwin_set.h"
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  #include "aquila_stock.h"
#endif
#include "dwin_font.h"

#include "../../../inc/MarlinConfig.h"

#include <string.h> // for memset

// Make sure DWIN_SendBuf is large enough to hold the largest string plus draw command and tail.
// Assume the narrowest (6 pixel) font and 2-byte gb2312-encoded characters.
uint8_t DWIN_SendBuf[11 + DWIN_WIDTH / 6 * 2] = { 0xAA };
uint8_t DWIN_BufTail[4] = { 0xCC, 0x33, 0xC3, 0x3C };
uint8_t databuf[26] = { 0 };
bool need_lcd_update = true;
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  namespace aquila_land { bool raw=false, thumbnail=false, fatal=false; }
  static aquila_land::Point wirePoint(uint16_t x, uint16_t y) {
    using namespace aquila_land;
    if (fatal && !raw && y >= Split) return {0,0,Invalid};
    return raw ? Point{x,y,x<W && y<H ? Main : Invalid} : map(x,y,thumbnail);
  }
#endif

// Send the data in the buffer plus the packet tail
void DWIN_Send(size_t &i) {
  ++i;
  for (uint8_t n = 0; n < i; ++n) { LCD_SERIAL.write(DWIN_SendBuf[n]); delayMicroseconds(1); }
  for (uint8_t n = 0; n < 4; ++n) { LCD_SERIAL.write(DWIN_BufTail[n]); delayMicroseconds(1); }
  need_lcd_update = true;
}

/*-------------------------------------- System variable function --------------------------------------*/

// Handshake (1: Success, 0: Fail)
bool DWIN_Handshake() {
  static int recnum = 0;
  #ifndef LCD_BAUDRATE
    #define LCD_BAUDRATE 115200
  #endif
  LCD_SERIAL.begin(LCD_BAUDRATE);
  const millis_t serial_connect_timeout = millis() + 1000UL;
  while (!LCD_SERIAL.connected() && PENDING(millis(), serial_connect_timeout)) { /*nada*/ }

  size_t i = 0;
  DWIN_Byte(i, 0x00);
  DWIN_Send(i);
  delay(10);

  while (LCD_SERIAL.available() > 0 && recnum < (signed)sizeof(databuf)) {
    databuf[recnum] = LCD_SERIAL.read();
    // ignore the invalid data
    if (databuf[0] != FHONE) { // prevent the program from running.
      if (recnum > 0) {
        recnum = 0;
        ZERO(databuf);
      }
      continue;
    }
    delay(10);
    recnum++;
  }

  return ( recnum >= 3
        && databuf[0] == FHONE
        && databuf[1] == '\0'
        && databuf[2] == 'O'
        && databuf[3] == 'K' );
}

#if HAS_LCD_BRIGHTNESS
  // Set LCD backlight (from DWIN Enhanced)
  //  brightness: 0x00-0xFF
  void DWIN_LCD_Brightness(const uint8_t brightness) {
    size_t i = 0;
    DWIN_Byte(i, 0x30);
    DWIN_Byte(i, brightness);
    DWIN_Send(i);
  }
#endif

// Set screen display direction
//  dir: 0=0°, 1=90°, 2=180°, 3=270°
void DWIN_Frame_SetDir(uint8_t dir) {
  size_t i = 0;
  DWIN_Byte(i, 0x34);
  DWIN_Byte(i, 0x5A);
  DWIN_Byte(i, 0xA5);
  DWIN_Byte(i, dir);
  DWIN_Send(i);
}

// Update display
void DWIN_UpdateLCD() {
  if (need_lcd_update) {
    size_t i = 0;
    DWIN_Byte(i, 0x3D);
    DWIN_Send(i);
    need_lcd_update = false;
  }
}

/*---------------------------------------- Drawing functions ----------------------------------------*/

// Clear screen
//  color: Clear screen color
void DWIN_Frame_Clear(const uint16_t color) {
  TERN_(AQUILA_PROUI_LANDSCAPE, aquila_purple::clearTiles();)
  size_t i = 0;
  DWIN_Byte(i, 0x01);
  DWIN_Word(i, color);
  DWIN_Send(i);
}

#if DISABLED(TJC_DISPLAY)

  // Draw a point
  //  color: point color
  //  width: point width   0x01-0x0F
  //  height: point height 0x01-0x0F
  //  x,y: upper left point
  void DWIN_Draw_Point(uint16_t color, uint8_t width, uint8_t height, uint16_t x, uint16_t y) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
    auto q=wirePoint(x,y);
    if(q.region==aquila_land::Invalid)return;
    const bool isMain = !aquila_land::raw && q.region==aquila_land::Main;
    const uint16_t bottom = (!aquila_land::raw && q.region!=aquila_land::Status) ? aquila_land::Footer : aquila_land::H;
    x=q.x; y=q.y; width=_MIN(width, uint16_t((isMain ? aquila_land::MainW : aquila_land::W)-x)); height=_MIN(height, uint16_t(bottom-y));
#endif

    size_t i = 0;
    DWIN_Byte(i, 0x02);
    DWIN_Word(i, color);
    DWIN_Byte(i, width);
    DWIN_Byte(i, height);
    DWIN_Word(i, x);
    DWIN_Word(i, y);
    DWIN_Send(i);
  }

  // Draw a map of multiple points using minimal amount of point drawing commands
  //  color: point color
  //  point_width: point width   0x01-0x0F
  //  point_height: point height 0x01-0x0F
  //  x,y: upper left point
  //  map_columns: columns in theh point map. each column is a byte in the map and contains 8 points
  //  map_rows: rows in the point map
  //  map: point bitmap. 2D array of points, 1 bit per point
  /// NOTE: Somewhat similar to U8G's drawBitmap() function, see https://github.com/olikraus/u8glib/wiki/userreference#drawbitmap
  void DWIN_Draw_PointMap(
    const uint16_t color,
    const uint8_t point_width, const uint8_t point_height,
    const uint16_t x, const uint16_t y,
    const uint16_t map_columns, const uint16_t map_rows,
    const uint8_t *map_data
  ) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
    for(uint16_t row=0;row<map_rows;++row) for(uint16_t col=0;col<map_columns;++col)
      for(uint8_t bit=0;bit<8;++bit) if(map_data[row*map_columns+col] & (1<<bit))
        DWIN_Draw_Point(color,point_width,point_height,x+(col*8+7-bit)*point_width,y+row*point_height);
    return;
#endif

    // At how many bytes should we flush the send buffer?
    // One byte is used (hidden) for F_HONE, and we need 4 bytes when appending a point.
    // So we should flush the send buffer when we have less than 5 bytes left.
    constexpr size_t flush_send_buffer_at = (COUNT(DWIN_SendBuf) - 1 - 4);

    // How long is the header of each draw command?
    // => 1B CMD, 2B COLOR, 1B WIDTH, 1B HEIGHT
    constexpr size_t command_header_size = 5;

    size_t i = 0;
    for (uint16_t row = 0; row < map_rows; row++) {
      for (uint16_t col = 0; col < map_columns; col++) {
        const uint8_t map_byte = map_data[(row * map_columns) + col];
        for (uint8_t bit = 0; bit < 8; bit++) {
          // Draw a point at this position?
          if (TEST(map_byte, bit)) {
            // Flush the send buffer and prepare next draw if either
            // a) The buffer reached the 'should flush' state, or
            // b) This is the first point to draw
            if (i >= flush_send_buffer_at || i == 0) {
              // Dispatch the current draw command
              if (i > command_header_size) DWIN_Send(i);

              // Prepare the next draw command
              i = 0;
              DWIN_Byte(i, 0x02); // cmd: draw point(s)
              DWIN_Word(i, color);
              DWIN_Byte(i, point_width);
              DWIN_Byte(i, point_height);
            }

            // Append point coordinates to draw command
            DWIN_Word(i, x + (point_width * ((8 * col) + (7 - bit)))); // x
            DWIN_Word(i, y + (point_height * (row)));                  // y
          }
        }
      }
    }

    // Dispatch final draw command if the buffer contains any points
    if (i > command_header_size) DWIN_Send(i);
  }

#endif // !TJC_DISPLAY

// Draw a line
//  color: Line segment color
//  xStart/yStart: Start point
//  xEnd/yEnd: End point
void DWIN_Draw_Line(uint16_t color, uint16_t xStart, uint16_t yStart, uint16_t xEnd, uint16_t yEnd) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  auto p=wirePoint(xStart,yStart), q=wirePoint(xEnd,yEnd);
  if(p.region==aquila_land::Invalid || q.region!=p.region)return;
  xStart=p.x;yStart=p.y;xEnd=q.x;yEnd=q.y;
#endif

  size_t i = 0;
  DWIN_Byte(i, 0x03);
  DWIN_Word(i, color);
  DWIN_Word(i, xStart);
  DWIN_Word(i, yStart);
  DWIN_Word(i, xEnd);
  DWIN_Word(i, yEnd);
  DWIN_Send(i);
}

// Draw a rectangle
//  mode: 0=frame, 1=fill, 2=XOR fill
//  color: Rectangle color
//  xStart/yStart: upper left point
//  xEnd/yEnd: lower right point
void DWIN_Draw_Rectangle(uint8_t mode, uint16_t color, uint16_t xStart, uint16_t yStart, uint16_t xEnd, uint16_t yEnd) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  auto p=wirePoint(xStart,yStart), q=wirePoint(xEnd,yEnd);
  // Dashboard instruments reuse a shared logical grid. Keep the end of a
  // small erase box in its starting instrument, not the neighboring cell.
  if (!aquila_land::raw && p.region>=aquila_land::Nozzle && p.region<=aquila_land::Z
      && xEnd>=xStart && xEnd-xStart<=32 && yEnd>=yStart && yEnd-yStart<24) {
    q = {uint16_t(p.x+xEnd-xStart),uint16_t(p.y+yEnd-yStart),p.region};
    if(q.x>=480 || q.y>=aquila_land::Footer)return;
  }
  if(p.region==aquila_land::Invalid || q.region!=p.region)return;
  xStart=p.x;yStart=p.y;xEnd=q.x;yEnd=q.y;
  if (!aquila_land::raw && p.region==aquila_land::Status && xStart==104 && xEnd==375) { xStart=0; xEnd=479; }
#endif

  size_t i = 0;
  DWIN_Byte(i, 0x05);
  DWIN_Byte(i, mode);
  DWIN_Word(i, color);
  DWIN_Word(i, xStart);
  DWIN_Word(i, yStart);
  DWIN_Word(i, xEnd);
  DWIN_Word(i, yEnd);
  DWIN_Send(i);
}

// Move a screen area
//  mode: 0, circle shift; 1, translation
//  dir: 0=left, 1=right, 2=up, 3=down
//  dis: Distance
//  color: Fill color
//  xStart/yStart: upper left point
//  xEnd/yEnd: bottom right point
void DWIN_Frame_AreaMove(uint8_t mode, uint8_t dir, uint16_t dis,
                         uint16_t color, uint16_t xStart, uint16_t yStart, uint16_t xEnd, uint16_t yEnd) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  auto p=wirePoint(xStart,yStart), q=wirePoint(xEnd,yEnd);
  if(p.region==aquila_land::Invalid || q.region!=p.region)return;
  xStart=p.x;yStart=p.y;xEnd=q.x;yEnd=q.y;
  if(!aquila_land::raw && p.region==aquila_land::Main && dir>=2) dis=aquila_land::small(dis);
#endif

  size_t i = 0;
  DWIN_Byte(i, 0x09);
  DWIN_Byte(i, (mode << 7) | dir);
  DWIN_Word(i, dis);
  DWIN_Word(i, color);
  DWIN_Word(i, xStart);
  DWIN_Word(i, yStart);
  DWIN_Word(i, xEnd);
  DWIN_Word(i, yEnd);
  DWIN_Send(i);
}

//Color: color
//x/y: Upper-left coordinate of the first pixel
void DWIN_Draw_DegreeSymbol(uint16_t Color, uint16_t x, uint16_t y) {
  DWIN_Draw_Point(Color, 1, 1, x + 1, y);
  DWIN_Draw_Point(Color, 1, 1, x + 2, y);
  DWIN_Draw_Point(Color, 1, 1, x, y + 1);
  DWIN_Draw_Point(Color, 1, 1, x + 3, y + 1);
  DWIN_Draw_Point(Color, 1, 1, x, y + 2);
  DWIN_Draw_Point(Color, 1, 1, x + 3, y + 2);
  DWIN_Draw_Point(Color, 1, 1, x + 1, y + 3);
  DWIN_Draw_Point(Color, 1, 1, x + 2, y + 3);
}

/*---------------------------------------- Text related functions ----------------------------------------*/

// Draw a string
//  widthAdjust: true=self-adjust character width; false=no adjustment
//  bShow: true=display background color; false=don't display background color
//  size: Font size
//  color: Character color
//  bColor: Background color
//  x/y: Upper-left coordinate of the string
//  *string: The string
//  rlimit: To limit the drawn string length
void DWIN_Draw_String(bool bShow, uint8_t size, uint16_t color, uint16_t bColor, uint16_t x, uint16_t y, PGM_P const string, uint16_t rlimit/*=0xFFFF*/) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  auto p=wirePoint(x,y);
  if(p.region==aquila_land::Invalid || !string)return;
  bool isMain=!aquila_land::raw && p.region==aquila_land::Main;
  if(isMain) size=aquila_land::mainFont(size);
  x=p.x; y=p.y;
  const uint16_t bound=isMain?272:480;
  const uint8_t fw=aquila_land::fontWidth(size);
  const uint16_t bottom = (!aquila_land::raw && p.region!=aquila_land::Status) ? aquila_land::Footer : aquila_land::H;
  if (y+2*fw>bottom || x>=bound) return;
  rlimit=_MIN(rlimit, uint16_t((bound-x)/fw), uint16_t(sizeof(DWIN_SendBuf)-12));
  if(!rlimit)return;
#endif


  constexpr uint8_t widthAdjust = 0;
  size_t i = 0;
  DWIN_Byte(i, 0x11);
  // Bit 7: widthAdjust
  // Bit 6: bShow
  // Bit 5-4: unused (0)
  // Bit 3-0: size
  DWIN_Byte(i, (widthAdjust * 0x80) | (bShow * 0x40) | size);
  DWIN_Word(i, color);
  DWIN_Word(i, bColor);
  DWIN_Word(i, x);
  DWIN_Word(i, y);
  DWIN_Text(i, string, rlimit);
  DWIN_Send(i);
}

/*---------------------------------------- Picture related functions ----------------------------------------*/

// Draw JPG and cached in #0 virtual display area
//  id: Picture ID
void DWIN_JPG_ShowAndCache(const uint8_t id) {
  size_t i = 0;
  DWIN_Word(i, 0x2200);
  DWIN_Byte(i, id);
  DWIN_Send(i);     // AA 23 00 00 00 00 08 00 01 02 03 CC 33 C3 3C
}

// Draw an Icon
//  IBD: The icon background display: 0=Background filtering is not displayed, 1=Background display \\When setting the background filtering not to display, the background must be pure black
//  BIR: Background image restoration: 0=Background image is not restored, 1=Automatically use virtual display area image for background restoration
//  BFI: Background filtering strength: 0=normal, 1=enhanced, (only valid when the icon background display=0)
//  libID: Icon library ID
//  picID: Icon ID
//  x/y: Upper-left point
void DWIN_ICON_Show(bool IBD, bool BIR, bool BFI, uint8_t libID, uint8_t picID, uint16_t x, uint16_t y) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  auto p=wirePoint(x,y);
  const auto e=aquila_stock::size(libID,picID);
  // Never send an unverified or oversize ROM ID, or silently slide it over its neighbour.
  if (!e.w || p.region==aquila_land::Invalid || p.x+e.w>aquila_land::W || p.y+e.h>aquila_land::H) return;
  x=p.x; y=p.y; IBD=true; BIR=false; BFI=false; // exactly Voxelab's 0x80|bank
#endif

#if DISABLED(AQUILA_PROUI_LANDSCAPE)
  NOMORE(x, DWIN_WIDTH - 1);
  NOMORE(y, DWIN_HEIGHT - 1); // -- ozy -- srl
#endif
  size_t i = 0;
  DWIN_Byte(i, 0x23);
  DWIN_Word(i, x);
  DWIN_Word(i, y);
  DWIN_Byte(i, (IBD << 7) | (BIR << 6) | (BFI << 5) | libID);
  DWIN_Byte(i, picID);
  DWIN_Send(i);
}

// Draw an Icon from SRAM
//  IBD: The icon background display: 0=Background filtering is not displayed, 1=Background display \\When setting the background filtering not to display, the background must be pure black
//  BIR: Background image restoration: 0=Background image is not restored, 1=Automatically use virtual display area image for background restoration
//  BFI: Background filtering strength: 0=normal, 1=enhanced, (only valid when the icon background display=0)
//  x/y: Upper-left point
//  addr: SRAM address
void DWIN_ICON_Show(bool IBD, bool BIR, bool BFI, uint16_t x, uint16_t y, uint16_t addr) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  if (aquila_land::raw) { if(x>=480 || y>=272)return; }
  else {
    auto p=wirePoint(x,y); if(p.region==aquila_land::Invalid)return;
    x=p.x; y=p.y;
  }
#endif

#if DISABLED(AQUILA_PROUI_LANDSCAPE)
  NOMORE(x, DWIN_WIDTH - 1);
  NOMORE(y, DWIN_HEIGHT - 1);
#endif
  size_t i = 0;
  DWIN_Byte(i, 0x24);
  DWIN_Word(i, x);
  DWIN_Word(i, y);
  DWIN_Byte(i, (IBD << 7) | (BIR << 6) | (BFI << 5) | 0x00);
  DWIN_Word(i, addr);
  DWIN_Send(i);
}

// Unzip the JPG picture to a virtual display area
//  n: Cache index
//  id: Picture ID
void DWIN_JPG_CacheToN(uint8_t n, uint8_t id) {
  size_t i = 0;
  DWIN_Byte(i, 0x25);
  DWIN_Byte(i, n);
  DWIN_Byte(i, id);
  DWIN_Send(i);
}

// Animate a series of icons
//  animID: Animation ID; 0x00-0x0F
//  animate: true on; false off;
//  libID: Icon library ID
//  picIDs: Icon starting ID
//  picIDe: Icon ending ID
//  x/y: Upper-left point
//  interval: Display time interval, unit 10mS
void DWIN_ICON_Animation(uint8_t animID, bool animate, uint8_t libID, uint8_t picIDs, uint8_t picIDe, uint16_t x, uint16_t y, uint16_t interval) {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  if (aquila_land::raw) { if(x>=480 || y>=272)return; }
  else {
    auto p=wirePoint(x,y); if(p.region==aquila_land::Invalid)return;
    x=p.x; y=p.y;
  }
#endif

#if DISABLED(AQUILA_PROUI_LANDSCAPE)
  NOMORE(x, DWIN_WIDTH - 1);
  NOMORE(y, DWIN_HEIGHT - 1); // -- ozy -- srl
#endif
  size_t i = 0;
  DWIN_Byte(i, 0x28);
  DWIN_Word(i, x);
  DWIN_Word(i, y);
  // Bit 7: animation on or off
  // Bit 6: start from begin or end
  // Bit 5-4: unused (0)
  // Bit 3-0: animID
  DWIN_Byte(i, (animate * 0x80) | 0x40 | animID);
  DWIN_Byte(i, libID);
  DWIN_Byte(i, picIDs);
  DWIN_Byte(i, picIDe);
  DWIN_Byte(i, interval);
  DWIN_Send(i);
}

// Animation Control
//  state: 16 bits, each bit is the state of an animation id
void DWIN_ICON_AnimationControl(uint16_t state) {
  size_t i = 0;
  DWIN_Byte(i, 0x29);
  DWIN_Word(i, state);
  DWIN_Send(i);
}

#endif // HAS_DWIN_E3V2 || IS_DWIN_MARLINUI
