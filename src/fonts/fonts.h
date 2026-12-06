#pragma once

#include <lvgl.h>

// Montserrat Bold bitmap fonts, pre-rendered into flash by tools/make_fonts.ps1.
// They use no RAM at runtime (unlike TrueType rendering, which cached glyphs in RAM).
// To add a size or characters, edit the list in the script and re-run it.
extern "C" {
extern const lv_font_t font_bold_53;  // Digits only: big RPM number
extern const lv_font_t font_bold_16;  // ENG/AIR values, trouble code caption, MAP number
extern const lv_font_t font_bold_15;  // Numbers beside the rings
extern const lv_font_t font_bold_14;  // ADV label, pills
extern const lv_font_t font_bold_12;  // Only "k", "P", "a": the kPa after the MAP number
extern const lv_font_t font_bold_11;  // Units (kPa, V, km/L, L/h)
}
