/**
 * DWIN Enhanced implementation for PRO UI
 * Based on the original work of: Miguel A. Risco-Castillo (MRISCOC)
 * Version: 3.21.1
 * Date: 2023/03/21
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as
 * published by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 */

#include "../../../inc/MarlinConfig.h"

#if ENABLED(DWIN_LCD_PROUI)

#include "dwin.h"
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  #include "../common/aquila_stock.h"
#endif

xy_int_t DWINUI::cursor = { 0 };
uint16_t DWINUI::textcolor = Def_Text_Color;       // Text color
uint16_t DWINUI::backcolor = Def_Background_Color; // Background color
uint16_t DWINUI::buttoncolor = Def_TitleBg_Color;  // Title color
uint8_t  DWINUI::fontid = font8x16;                // Font size 8x16
FSTR_P const DWINUI::Author = F(STRING_CONFIG_H_AUTHOR);

void (*DWINUI::onTitleDraw)(TitleClass* title) = nullptr;

void DWINUI::init() {
  cursor.reset();
  textcolor = HMI_data.Text_Color;
  backcolor = HMI_data.Background_Color;
  buttoncolor = HMI_data.TitleBg_Color;
  fontid = font8x16;
}

// Set text/number font
void DWINUI::setFont(fontid_t fid) { fontid = fid; }

// Get font character width
uint8_t DWINUI::fontWidth(fontid_t fid) {
  switch (fid) {
    #if DISABLED(TJC_DISPLAY)
      case font6x12 : return 6;
      case font20x40: return 20;
      case font24x48: return 24;
      case font28x56: return 28;
      case font32x64: return 32;
    #endif
    case font8x16 : return 8;
    case font10x20: return 10;
    case font12x24: return 12;
    case font14x28: return 14;
    case font16x32: return 16;
    default: return 0;
  }
}

// Get font character height
uint8_t DWINUI::fontHeight(fontid_t fid) {
  switch (fid) {
    #if DISABLED(TJC_DISPLAY)
      case font6x12 : return 12;
      case font20x40: return 40;
      case font24x48: return 48;
      case font28x56: return 56;
      case font32x64: return 64;
    #endif
    case font8x16 : return 16;
    case font10x20: return 20;
    case font12x24: return 24;
    case font14x28: return 28;
    case font16x32: return 32;
    default: return 0;
  }
}

// Get screen x coordinates from text column
uint16_t DWINUI::ColToX(uint8_t col) { return col * fontWidth(fontid); }

// Get screen y coordinates from text row
uint16_t DWINUI::RowToY(uint8_t row) { return row * fontHeight(fontid); }

// Set text/number color
void DWINUI::SetColors(uint16_t fgcolor, uint16_t bgcolor, uint16_t alcolor) {
  textcolor = fgcolor;
  backcolor = bgcolor;
  buttoncolor = alcolor;
}
void DWINUI::SetTextColor(uint16_t fgcolor) {
  textcolor = fgcolor;
}
void DWINUI::SetBackgroundColor(uint16_t bgcolor) {
  backcolor = bgcolor;
}
void DWINUI::SetButtonColor(uint16_t alcolor) {
  buttoncolor = alcolor;
}

// Moves cursor to point
//  x: abscissa of the display
//  y: ordinate of the display
//  point: xy coordinate
void DWINUI::MoveTo(int16_t x, int16_t y) {
  cursor.x = x;
  cursor.y = y;
}
void DWINUI::MoveTo(xy_int_t point) {
  cursor = point;
}

// Moves cursor relative to the actual position
//  x: abscissa of the display
//  y: ordinate of the display
//  point: xy coordinate
void DWINUI::MoveBy(int16_t x, int16_t y) {
  cursor.x += x;
  cursor.y += y;
}
void DWINUI::MoveBy(xy_int_t point) {
  cursor += point;
}

// Draw a Centered string using arbitrary x1 and x2 margins
void DWINUI::Draw_CenteredString(bool bShow, fontid_t fid, uint16_t color, uint16_t bColor, uint16_t x1, uint16_t x2, uint16_t y, PGM_P const string) {
  #if ENABLED(AQUILA_PROUI_LANDSCAPE)
    const uint8_t w = aquila_land::fontWidth(!aquila_land::raw && y<STATUS_Y ? aquila_land::mainFont(fid) : fid);
    if (!string) return;
    // The center-at-x overload passes (2*x,0), i.e. [0,2*x].
    if (!x2 && x1) { x2 = x1; x1 = 0; }
    const size_t span = (x2 >= x1 ? x2-x1 : 0), chars = strlen_P(string);
    // Saturate BEFORE subtracting. A long filename or fault must not wrap x to 65535.
    const uint16_t x = x1 + (chars <= span / w ? (span - chars*w)/2 : 0);
  #else
    const uint16_t x = _MAX(0U, x2 + x1 - strlen_P(string) * fontWidth(fid)) / 2 - 1;
  #endif
  DWIN_Draw_String(bShow, fid, color, bColor, x, y, string);
}

// Draw a char
//  color: Character color
//  x: abscissa of the display
//  y: ordinate of the display
//  c: ASCII code of char
void DWINUI::Draw_Char(uint16_t color, uint16_t x, uint16_t y, const char c) {
  const char string[2] = { c, 0};
  DWIN_Draw_String(false, fontid, color, backcolor, x, y, string, 1);
}

// Draw a char at cursor position and increment cursor
void DWINUI::Draw_Char(uint16_t color, const char c) {
  Draw_Char(color, cursor.x, cursor.y, c);
  MoveBy(fontWidth(fontid), 0);
}

// Draw a string at cursor position
//  color: Character color
//  *string: The string
//  rlimit: For draw less chars than string length use rlimit
void DWINUI::Draw_String(PGM_P const string, uint16_t rlimit) {
  DWIN_Draw_String(false, fontid, textcolor, backcolor, cursor.x, cursor.y, string, rlimit);
  MoveBy(strlen(string) * fontWidth(fontid), 0);
}
void DWINUI::Draw_String(uint16_t color, PGM_P const string, uint16_t rlimit) {
  DWIN_Draw_String(false, fontid, color, backcolor, cursor.x, cursor.y, string, rlimit);
  MoveBy(strlen(string) * fontWidth(fontid), 0);
}

// Draw a numeric integer value
//  bShow: true=display background color; false=don't display background color
//  signedMode: 1=signed; 0=unsigned
//  fid: Font ID
//  color: Character color
//  bColor: Background color
//  iNum: Number of digits
//  x/y: Upper-left coordinate
//  value: Integer value
void DWINUI::Draw_Int(uint8_t bShow, bool signedMode, fontid_t fid, uint16_t color, uint16_t bColor, uint8_t iNum, uint16_t x, uint16_t y, long value) {
  char nstr[10];
  sprintf_P(nstr, PSTR("%*li"), (signedMode ? iNum + 1 : iNum), value);
  DWIN_Draw_String(bShow, fid, color, bColor, x, y, nstr);
}

// Draw a numeric float value
//  bShow: true=display background color; false=don't display background color
//  signedMode: 1=signed; 0=unsigned
//  fid: Font ID
//  color: Character color
//  bColor: Background color
//  iNum: Number of digits
//  fNum: Number of decimal digits
//  x/y: Upper-left coordinate
//  value: float value
void DWINUI::Draw_Float(uint8_t bShow, bool signedMode, fontid_t fid, uint16_t color, uint16_t bColor, uint8_t iNum, uint8_t fNum, uint16_t x, uint16_t y, float value) {
  char nstr[10];
  DWIN_Draw_String(bShow, fid, color, bColor, x, y, dtostrf(value, iNum + (signedMode ? 2 : 1) + fNum, fNum, nstr));
}

// ------------------------- Icons -------------------------------//

// Draw an Icon and select library automatically
//  BG: The icon background display: false=Background filtering is not displayed, true=Background display
//  libID: Icon library ID
//  picID: Icon ID
//  x/y: Upper-left point
void DWINUI::ICON_Show(bool BG, uint8_t icon, uint16_t x, uint16_t y) {
  #if ENABLED(AQUILA_PROUI_LANDSCAPE)
    (void)BG;
    using namespace aquila_land;
    const auto p = raw ? Point{x,y,Main} : map(x,y,thumbnail);
    if (p.region==Invalid || (fatal && y>=Split && !raw)) return;
    const bool dash = !raw && p.region>=Nozzle && p.region<=Z;
    Physical physical;
    // The 24px stock telemetry glyphs have a dedicated column; don't cover a digit.
    if (dash) {
      const uint8_t stock = p.region==Nozzle?9:p.region==Bed?10:p.region==Feed?11:p.region==Offset?12:0;
      if (stock) {
        #if AQUILA_PURPLE_PANEL_ICONS
          DWIN_ICON_Show(true,false,false,9,stock,351,p.y);
        #else
          aquila_purple::glyph(stock,353,p.y+2,HMI_data.Indicator_Color);
        #endif
      }
      return; // other dashboard rows are already labeled in full
    }
    x=p.x; y=p.y;
    if (x==ICOX) {
      const uint8_t smallid = icon==ICON_HotendTemp || icon==ICON_SetEndTemp ? 9
                            : icon==ICON_BedTemp || icon==ICON_SetBedTemp ? 10
                            : icon==ICON_Speed || icon==ICON_Setspeed ? 11
                            : icon==ICON_Zoffset || icon==ICON_SetZOffset ? 12 : 0;
      if (smallid) {
        #if AQUILA_PURPLE_PANEL_ICONS
          DWIN_ICON_Show(true,false,false,9,smallid,x,y);
        #else
          aquila_purple::glyph(smallid,x+2,y+2,HMI_data.Text_Color);
        #endif
        return;
      }
    }
    if (icon==ICON_Back || (icon==ICON_More && x>100)) {
      #if AQUILA_PURPLE_PANEL_ICONS
        DWIN_ICON_Show(true,false,false,9,icon==ICON_Back?25:26,x+2,y+2);
      #else
        aquila_purple::glyph(icon==ICON_Back?25:26,x+2,y+2,HMI_data.Text_Color);
      #endif
      return;
    }
    if (x+16>aquila_land::W || y+16>aquila_land::Footer) return;
    const uint16_t c=HMI_data.Text_Color;
    // There is no stock per-menu-item library. A page, folder and alignment grid
    // are drawn inside a 14x14 cell, without interpreting the old portrait ID as ROM.
    if (icon==ICON_File || icon==ICON_Binary) {
      DWIN_Draw_Rectangle(0,c,x+2,y+1,x+12,y+14);
      DWIN_Draw_Line(c,x+5,y+6,x+9,y+6);
      DWIN_Draw_Line(c,x+5,y+9,x+10,y+9);
    } else if (icon==ICON_More) {
      DWIN_Draw_Rectangle(0,c,x,y+4,x+14,y+13);
      DWIN_Draw_Line(c,x+1,y+2,x+6,y+2);
    } else if (icon==ICON_Level || icon==ICON_Tram || icon==ICON_Probe) {
      DWIN_Draw_Rectangle(0,c,x+1,y+1,x+13,y+13);
      DWIN_Draw_Line(c,x+7,y+1,x+7,y+13);
      DWIN_Draw_Line(c,x+1,y+7,x+13,y+7);
    } else if (icon==ICON_PrintTime || icon==ICON_RemainTime) {
      DWIN_Draw_Rectangle(0,c,x+2,y+2,x+13,y+13);
      DWIN_Draw_Line(c,x+7,y+4,x+7,y+8);
      DWIN_Draw_Line(c,x+7,y+8,x+11,y+8);
    } else { // neutral item marker, alongside the real localized item name
      DWIN_Draw_Rectangle(0,c,x+4,y+4,x+10,y+10);
    }
  #else
    DWIN_ICON_Show(BG, false, !BG, ICON, icon, x, y);
  #endif
}

// ------------------------- Buttons ------------------------------//

void DWINUI::Draw_Select_Box(uint16_t xpos, uint16_t ypos) {
  const uint16_t c1 = HMI_data.Cursor_Color;
  DWIN_Draw_Rectangle(0, c1, xpos - 1, ypos - 1, xpos + 100, ypos + 38);
  DWIN_Draw_Rectangle(0, c1, xpos - 2, ypos - 2, xpos + 101, ypos + 39);
}

void DWINUI::Draw_Button(uint16_t color, uint16_t bcolor, uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, PGM_P const caption) {
  DWIN_Draw_Rectangle(1, bcolor, x1, y1, x2, y2);
  Draw_CenteredString(0, fontid, color, bcolor, x1, x2, (y2 + y1 - fontHeight()) / 2, caption);
}

void DWINUI::Draw_Button(uint8_t id, uint16_t x, uint16_t y, bool sel) {
  if (sel) { Draw_Select_Box(x, y); }
  switch (id) {
    case BTN_Continue: Draw_Button(GET_TEXT_F(MSG_BUTTON_CONTINUE), x, y); break;
    case BTN_Cancel  : Draw_Button(GET_TEXT_F(MSG_BUTTON_CANCEL),   x, y); break;
    case BTN_Confirm : Draw_Button(GET_TEXT_F(MSG_BUTTON_CONFIRM),  x, y); break;
    case BTN_Print   : Draw_Button(GET_TEXT_F(MSG_BUTTON_PRINT),    x, y); break;
    case BTN_Save    : Draw_Button(GET_TEXT_F(MSG_BUTTON_SAVE),     x, y); break;
    case BTN_Purge   : Draw_Button(GET_TEXT_F(MSG_BUTTON_PURGE),    x, y); break;
    default: break;
  }
}

void DWINUI::Draw_Button(uint8_t id, uint16_t x, uint16_t y) {
  Draw_Button(id, x, y, false);
}

// -------------------------- Extra -------------------------------//

// Draw a circle filled with color
//  bcolor: fill color
//  x: the abscissa of the center of the circle
//  y: ordinate of the center of the circle
//  r: circle radius
void DWINUI::Draw_FillCircle(const uint16_t bcolor, const uint16_t x, const uint16_t y, const uint8_t r) {
  const uint16_t r2 = sq(r);
  DWIN_Draw_Line(bcolor, x - r, y, x + r, y);

  const uint8_t step = TERN(TJC_DISPLAY, 2, 1);
  for (uint16_t b = step; b <= r; b += step) {
    const uint16_t a = SQRT(r2 - sq(b));
    DWIN_Draw_Line(bcolor, x - a, y + b, x + a, y + b);
    DWIN_Draw_Line(bcolor, x - a, y - b, x + a, y - b);
  }
}

// Color Interpolator through Red->Orange->Yellow->Green->Blue (Pro UI)
//  val : Interpolator minv..maxv
//  minv : Minimum value
//  maxv : Maximum value
uint16_t DWINUI::RainbowInt(int16_t val, int16_t minv, int16_t maxv) {
  const int16_t limv = _MAX(abs(minv), abs(maxv));
  float n = (minv >= 0) ? float(val - minv) / (maxv - minv + 1) : (float)val / limv;
  LIMIT(n, -1, 1);

  constexpr uint8_t maxB = 28, maxR = 28, maxG = 38;
  uint8_t R, G, B;
       if (n <= -0.5f) { R = 0;            G = maxG * (1.0f + n); B = maxB; }
  else if (n <=  0.0f) { R = 0;            G = maxG;              B = maxB * (-n) * 2; }
  else if (n <   0.5f) { R = maxR * n * 2; G = maxG;              B = 0; }
  else                 { R = maxR;         G = maxG * (1.0f - n); B = 0; }
  return RGB(R, G, B);
}

// Draw a checkbox
//  Color: frame color
//  bColor: Background color
//  x/y: Upper-left point
//  mode : 0 : unchecked, 1 : checked
void DWINUI::Draw_Checkbox(uint16_t color, uint16_t bcolor, uint16_t x, uint16_t y, bool checked=false) {
  DWIN_Draw_Rectangle(0, color, x + 2, y + 2, x + 17, y + 17);
  DWIN_Draw_Rectangle(1, checked ? color : bcolor, x + 6, y + 6, x + 13, y + 13);
}

// Clear Menu by filling the menu area with background color
void DWINUI::ClearMainArea() {
#if ENABLED(AQUILA_PROUI_LANDSCAPE)
  aquila_purple::clearTiles();
  if(aquila_land::thumbnail) { aquila_land::thumbnail=false; DWIN_Draw_Dashboard(); }
  // Wipe the extra tile gutter, including stale thumbnail pixels at x276..293.
  if (!aquila_land::fatal) { // preserve the blacked-out right side on a fatal stop
    aquila_land::Physical n;
    DWIN_Draw_Rectangle(1,HMI_data.TitleBg_Color,272,0,293,20);
    DWIN_Draw_Rectangle(1,HMI_data.Background_Color,272,21,293,250);
  }
#endif

  DWIN_Draw_Rectangle(1, HMI_data.Background_Color, 0, TITLE_HEIGHT, DWIN_WIDTH - 1, STATUS_Y - 1);
}

/* Title Class ==============================================================*/

TitleClass Title;

void TitleClass::draw() {
  if (DWINUI::onTitleDraw != nullptr) (*DWINUI::onTitleDraw)(this);
}

void TitleClass::SetCaption(PGM_P const title) {
  if ( caption == title ) return;
  const uint8_t len = _MIN(sizeof(caption) - 1, strlen(title));
  memcpy(&caption[0], title, len);
  caption[len] = '\0';
}

void TitleClass::ShowCaption(PGM_P const title) {
  SetCaption(title);
  draw();
}

#endif // DWIN_LCD_PROUI
