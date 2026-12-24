// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

namespace AquilaGeometry {
  constexpr int16_t MIN_INSET = 10, MAX_INSET = 60;
  constexpr uint32_t SETTINGS_TAG = 0x31475141; // AQG1; zero in stock non-planar EEPROM
  constexpr bool compatible_predecessor(uint32_t hash) {
    return hash == 0x096648A7UL /* July release */ || hash == 0xBD595C12UL /* Part 1 stock */
        || hash == 0x97AB2EC9UL /* Part 1 BFT */;
  }
  struct Record {
    uint32_t tag;
    int16_t inset, home_x, home_y;
    uint8_t reserved[26];
  };
  static_assert(sizeof(Record) == 36, "Aquila geometry must preserve the V90 EEPROM layout");
  struct UserSettings {
    int16_t inset, home_x, home_y;
    void defaults() { inset = MIN_INSET; home_x = home_y = 110; }
    Record pack() const {
      Record r{}; r.tag = SETTINGS_TAG; r.inset = inset; r.home_x = home_x; r.home_y = home_y; return r;
    }
    void unpack(const Record &r) {
      defaults();
      if (r.tag != SETTINGS_TAG) return;
      if (r.inset >= MIN_INSET && r.inset <= MAX_INSET) inset = r.inset;
      // Stock slot is all zero, and the inset-only version has zero reserved bytes.
      if (r.home_x >= 10 && r.home_x <= 185 && r.home_y >= 10 && r.home_y <= 210) {
        home_x = r.home_x; home_y = r.home_y;
      }
    }
  };
  extern UserSettings user;
  struct Bounds {
    float l, r, f, b;
    bool contains(float x, float y) const { return x >= l && x <= r && y >= f && y <= b; }
    bool rectangle(float x0, float y0, float x1, float y1) const {
      return x0 < x1 && y0 < y1 && contains(x0, y0) && contains(x1, y1);
    }
  };
  // Absolute probe coordinates of the physically verified 220 mm PEI setup.
  // The rightmost tested probe X is 185 even though X travel nominally allows 188.
  inline Bounds bounds(float l, float r, float f, float b, int16_t inset) {
    const float near = inset, far = 220 - inset;
    const float right = far < 185 ? far : 185;
    return { l < near ? near : l, r > right ? right : r,
             f < near ? near : f, b > far ? far : b };
  }
}
