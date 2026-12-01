#include "dashboard.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../config.h"
#include "fonts/fonts.h"

namespace dashboard {
namespace {

/************************************************************************************
 *            Palette
 ************************************************************************************/
constexpr uint32_t kBackground = 0x0B0C10;
constexpr uint32_t kTrack = 0x2A2D33;  // Unfilled part of every arc/ring
constexpr uint32_t kTextPrimary = 0xF2F2F2;
constexpr uint32_t kTextSecondary = 0x9CA3AF;
constexpr uint32_t kChipBackground = 0x1F2329;

constexpr uint32_t kRpmEdge = 0x22C55E;     // Top arc
constexpr uint32_t kTempCold = 0x3B82F6;    // Left arc, bottom end
constexpr uint32_t kTempHot = 0xF59E0B;     // Left arc, top end
constexpr uint32_t kVoltEdge = 0x06B6D4;    // Right arc
constexpr uint32_t kRideEdge = 0x8B5CF6;    // Bottom arc
constexpr uint32_t kRpmRing = 0xEF4444;     // Outer ring
constexpr uint32_t kTempRing = 0xF59E0B;    // Middle ring
constexpr uint32_t kVoltRing = 0x3B82F6;    // Inner ring
constexpr uint32_t kWifiOnText = 0x4ADE80;
constexpr uint32_t kWifiOnBg = 0x16331F;
constexpr uint32_t kWifiOffText = 0xF87171;
constexpr uint32_t kWifiOffBg = 0x3A1A1C;

/************************************************************************************
 *            Geometry (screen pixels, origin top-left, 240x240)
 *  LVGL angles: 0 = 3 o'clock, increasing clockwise (90 = 6 o'clock, 270 = 12 o'clock).
 ************************************************************************************/
constexpr int32_t kCenter = config::kScreenWidth / 2;

constexpr int32_t kEdgeDiameter = 232;
constexpr int32_t kEdgeWidth = 5;
// Each edge arc spans 70 degrees, centred on 12, 9, 3 and 6 o'clock.
constexpr int32_t kTopStart = 235, kTopEnd = 305;
constexpr int32_t kLeftStart = 145, kLeftEnd = 215;  // 145 = lower end
constexpr int32_t kRightStart = 325, kRightEnd = 35;  // 35 = lower end
constexpr int32_t kBottomStart = 55, kBottomEnd = 125;

constexpr int32_t kRingsX = 156, kRingsY = 98;
constexpr int32_t kRingWidth = 6;
constexpr int32_t kRingDiameters[] = {56, 42, 28};  // RPM, temperature, voltage

constexpr int32_t kClockX = 85;
constexpr int32_t kLeftColumnX = 32, kRightColumnX = 208;  // Kept clear of the edge arcs
constexpr int32_t kHoursY = 98, kMinutesY = 150;

constexpr int kGradientSegments = 14;

/************************************************************************************
 *            Fonts
 ************************************************************************************/
constexpr int32_t kClockFontSize = 52;
constexpr int32_t kValueFontSize = 16;

const lv_font_t *smallFont = &lv_font_montserrat_14;  // Built-in; also has the LV_SYMBOL_* icons
const lv_font_t *clockFont = smallFont;
const lv_font_t *valueFont = smallFont;

// Renders Montserrat Bold at any pixel size. Falls back to the small built-in font if out of memory.
const lv_font_t *createBoldFont(int32_t size) {
    lv_font_t *font = lv_tiny_ttf_create_data(montserrat_bold_ttf, montserrat_bold_ttf_size, size);
    if (font == nullptr) {
        LV_LOG_WARN("Could not create %d px font", static_cast<int>(size));
        return smallFont;
    }
    font->fallback = smallFont;  // Glyphs missing from Montserrat (LV_SYMBOL_* icons) come from here
    return font;
}

/************************************************************************************
 *            Widgets
 ************************************************************************************/
lv_obj_t *rpmEdge, *voltEdge, *rideEdge;
lv_obj_t *tempSegments[kGradientSegments];
lv_obj_t *rings[3];

lv_obj_t *rpmPercentLabel;
lv_obj_t *dateLabel;
lv_obj_t *wifiChip, *wifiLabel;
lv_obj_t *hoursLabel, *minutesLabel;
lv_obj_t *tempSideValue, *voltSideValue;
lv_obj_t *rpmStat, *tempStat, *voltStat;
lv_obj_t *rideLabel;

/************************************************************************************
 *            Helpers
 ************************************************************************************/
float clampFraction(float value, float min, float max) {
    if (max <= min) return 0;
    const float f = (value - min) / (max - min);
    return f < 0 ? 0 : (f > 1 ? 1 : f);
}

// Places an object so its centre is at screen pixel (x, y). Stays centred if its size changes.
void placeAt(lv_obj_t *obj, int32_t x, int32_t y) { lv_obj_align(obj, LV_ALIGN_CENTER, x - kCenter, y - kCenter); }

lv_obj_t *makeLabel(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    lv_label_set_text(label, text);
    return label;
}

// A display-only arc centred at (x, y): no knob, not clickable, round ends.
lv_obj_t *makeArc(lv_obj_t *parent, int32_t x, int32_t y, int32_t diameter, int32_t width, uint32_t color) {
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, diameter, diameter);
    placeAt(arc, x, y);
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_set_clickable(arc, false);
    lv_arc_set_range(arc, 0, 1000);  // Values are fractions in 0.1% steps
    lv_arc_set_value(arc, 0);

    static constexpr lv_part_t kArcParts[] = {LV_PART_MAIN, LV_PART_INDICATOR};
    for (lv_part_t part : kArcParts) {
        lv_obj_set_style_arc_width(arc, width, part);
        lv_obj_set_style_arc_rounded(arc, true, part);
    }
    lv_obj_set_style_arc_color(arc, lv_color_hex(kTrack), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR);
    return arc;
}

lv_obj_t *makeEdgeArc(lv_obj_t *parent, int32_t start, int32_t end, uint32_t color, lv_arc_mode_t mode) {
    lv_obj_t *arc = makeArc(parent, kCenter, kCenter, kEdgeDiameter, kEdgeWidth, color);
    lv_arc_set_bg_angles(arc, start, end);
    lv_arc_set_mode(arc, mode);
    return arc;
}

void setArcFraction(lv_obj_t *arc, float fraction) { lv_arc_set_value(arc, lroundf(fraction * 1000)); }

// Rounded "chip" with a label inside, sized to its content.
lv_obj_t *makeChip(lv_obj_t *parent, uint32_t bg, lv_obj_t **labelOut, const lv_font_t *font, uint32_t textColor, const char *text) {
    lv_obj_t *chip = lv_obj_create(parent);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(chip, lv_color_hex(bg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(chip, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(chip, 1, LV_PART_MAIN);
    lv_obj_set_clickable(chip, false);
    *labelOut = makeLabel(chip, font, textColor, text);
    return chip;
}

// Left edge arc: a grey track plus short coloured segments that fade from blue to orange.
// (LVGL arcs can't draw a gradient along the curve, so it is built from segments.)
void createTemperatureEdge(lv_obj_t *parent) {
    lv_obj_t *track = makeArc(parent, kCenter, kCenter, kEdgeDiameter, kEdgeWidth, kTrack);
    lv_arc_set_bg_angles(track, kLeftStart, kLeftEnd);

    for (int i = 0; i < kGradientSegments; i++) {
        const uint8_t mix = static_cast<uint8_t>(255 * i / (kGradientSegments - 1));
        const lv_color_t color = lv_color_mix(lv_color_hex(kTempHot), lv_color_hex(kTempCold), mix);

        lv_obj_t *segment = makeArc(parent, kCenter, kCenter, kEdgeDiameter, kEdgeWidth, kTrack);
        lv_obj_set_style_arc_color(segment, color, LV_PART_MAIN);
        lv_obj_set_style_arc_opa(segment, LV_OPA_TRANSP, LV_PART_INDICATOR);
        lv_obj_set_hidden(segment, true);
        tempSegments[i] = segment;
    }
}

void setTemperatureEdge(float fraction) {
    const float span = kLeftEnd - kLeftStart;
    const float step = span / kGradientSegments;
    const float fillEnd = kLeftStart + fraction * span;

    for (int i = 0; i < kGradientSegments; i++) {
        const float start = kLeftStart + i * step;
        const bool visible = fillEnd > start;
        lv_obj_set_hidden(tempSegments[i], !visible);
        if (visible) {
            const float end = fminf(start + step, fillEnd);
            lv_arc_set_bg_angles(tempSegments[i], lroundf(start), lroundf(end));
        }
    }
}

// Side column: small caption on top, value in the middle, unit chip below.
lv_obj_t *makeSideColumn(lv_obj_t *parent, int32_t x, const char *caption, uint32_t captionColor, const char *unit) {
    lv_obj_t *captionLabel = makeLabel(parent, smallFont, captionColor, caption);
    placeAt(captionLabel, x, 98);

    lv_obj_t *value = makeLabel(parent, valueFont, kTextPrimary, "--");
    placeAt(value, x, 120);

    lv_obj_t *unitLabel;
    lv_obj_t *chip = makeChip(parent, kChipBackground, &unitLabel, smallFont, kTextSecondary, unit);
    lv_obj_set_style_pad_hor(chip, 5, LV_PART_MAIN);
    placeAt(chip, x, 142);
    return value;
}

// One row under the rings: a coloured bullet and a value.
lv_obj_t *makeStatRow(lv_obj_t *parent, int32_t y, uint32_t color) {
    lv_obj_t *bullet = makeLabel(parent, smallFont, color, LV_SYMBOL_BULLET);
    lv_obj_align(bullet, LV_ALIGN_TOP_LEFT, 130, y - 8);

    lv_obj_t *value = makeLabel(parent, valueFont, kTextPrimary, "--");
    lv_obj_align(value, LV_ALIGN_TOP_LEFT, 142, y - 10);
    return value;
}

// lv_label_set_text redraws even when the text is the same; this skips that.
void setTextIfChanged(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

}  // namespace

/************************************************************************************
 *            Public API
 ************************************************************************************/
void create(lv_obj_t *screen) {
    clockFont = createBoldFont(kClockFontSize);
    valueFont = createBoldFont(kValueFontSize);

    lv_obj_set_style_bg_color(screen, lv_color_hex(kBackground), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(screen, LV_SCROLLBAR_MODE_OFF);

    // Edge arcs. Right and bottom fill "backwards" so every arc fills from its lower/left end.
    rpmEdge = makeEdgeArc(screen, kTopStart, kTopEnd, kRpmEdge, LV_ARC_MODE_NORMAL);
    createTemperatureEdge(screen);
    voltEdge = makeEdgeArc(screen, kRightStart, kRightEnd, kVoltEdge, LV_ARC_MODE_REVERSE);
    rideEdge = makeEdgeArc(screen, kBottomStart, kBottomEnd, kRideEdge, LV_ARC_MODE_REVERSE);

    rpmPercentLabel = makeLabel(screen, valueFont, kTextSecondary, "--%");
    placeAt(rpmPercentLabel, kCenter, 30);

    // Date + WiFi chip
    dateLabel = makeLabel(screen, valueFont, kTextSecondary, "---");
    placeAt(dateLabel, 82, 58);
    wifiChip = makeChip(screen, kWifiOffBg, &wifiLabel, valueFont, kWifiOffText, LV_SYMBOL_WIFI " OFF");
    placeAt(wifiChip, 165, 58);

    // Big clock
    hoursLabel = makeLabel(screen, clockFont, kTextPrimary, "--");
    placeAt(hoursLabel, kClockX, kHoursY);
    minutesLabel = makeLabel(screen, clockFont, kTextPrimary, "--");
    placeAt(minutesLabel, kClockX, kMinutesY);

    // Concentric rings, full circles starting at 12 o'clock
    const uint32_t ringColors[] = {kRpmRing, kTempRing, kVoltRing};
    for (int i = 0; i < 3; i++) {
        rings[i] = makeArc(screen, kRingsX, kRingsY, kRingDiameters[i], kRingWidth, ringColors[i]);
        lv_arc_set_rotation(rings[i], 270);
        lv_arc_set_bg_angles(rings[i], 0, 360);
    }
    rpmStat = makeStatRow(screen, 142, kRpmRing);
    tempStat = makeStatRow(screen, 162, kTempRing);
    voltStat = makeStatRow(screen, 182, kVoltRing);

    // Side columns
    tempSideValue = makeSideColumn(screen, kLeftColumnX, "ENG", kTempHot, "\xC2\xB0" "C");
    voltSideValue = makeSideColumn(screen, kRightColumnX, LV_SYMBOL_BATTERY_FULL, kVoltEdge, "V");

    // Ride time
    rideLabel = makeLabel(screen, valueFont, kTextSecondary, "0h00m");
    placeAt(rideLabel, kCenter, 206);
}

void setRpm(int32_t rpm) {
    const float f = clampFraction(rpm, 0, config::kRpmMax);
    setArcFraction(rpmEdge, f);
    setArcFraction(rings[0], f);

    char text[16];
    snprintf(text, sizeof(text), "%d%%", static_cast<int>(lroundf(f * 100)));
    setTextIfChanged(rpmPercentLabel, text);
    snprintf(text, sizeof(text), "%ld", static_cast<long>(rpm));
    setTextIfChanged(rpmStat, text);
}

void setEngineTemp(float celsius) {
    const float f = clampFraction(celsius, config::kTempMin, config::kTempMax);
    setTemperatureEdge(f);
    setArcFraction(rings[1], f);

    char text[16];
    snprintf(text, sizeof(text), "%.0f", celsius);
    setTextIfChanged(tempSideValue, text);
    snprintf(text, sizeof(text), "%.0f\xC2\xB0", celsius);
    setTextIfChanged(tempStat, text);
}

void setBatteryVoltage(float volts) {
    const float f = clampFraction(volts, config::kVoltMin, config::kVoltMax);
    setArcFraction(voltEdge, f);
    setArcFraction(rings[2], f);

    char text[16];
    snprintf(text, sizeof(text), "%.1f", volts);
    setTextIfChanged(voltSideValue, text);
    snprintf(text, sizeof(text), "%.1fV", volts);
    setTextIfChanged(voltStat, text);
}

void setWifiConnected(bool connected) {
    static int8_t shown = -1;
    if (shown == connected) return;
    shown = connected;

    lv_obj_set_style_bg_color(wifiChip, lv_color_hex(connected ? kWifiOnBg : kWifiOffBg), LV_PART_MAIN);
    lv_obj_set_style_text_color(wifiLabel, lv_color_hex(connected ? kWifiOnText : kWifiOffText), LV_PART_MAIN);
    lv_label_set_text(wifiLabel, connected ? LV_SYMBOL_WIFI " ON" : LV_SYMBOL_WIFI " OFF");
}

void setTime(const struct tm &now) {
    static const char *const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

    char text[24];
    snprintf(text, sizeof(text), "%02d", now.tm_hour);
    setTextIfChanged(hoursLabel, text);
    snprintf(text, sizeof(text), "%02d", now.tm_min);
    setTextIfChanged(minutesLabel, text);

    // e.g. "Wed. 2·12" (day·month)
    snprintf(text, sizeof(text), "%s. %d\xC2\xB7%d", kDays[now.tm_wday % 7], now.tm_mday, now.tm_mon + 1);
    setTextIfChanged(dateLabel, text);
}

void setRideTime(uint32_t seconds) {
    const uint32_t minutes = seconds / 60;
    setArcFraction(rideEdge, clampFraction(minutes, 0, config::kRideGoalMinutes));

    char text[24];
    snprintf(text, sizeof(text), "%luh%02lum", static_cast<unsigned long>(minutes / 60), static_cast<unsigned long>(minutes % 60));
    setTextIfChanged(rideLabel, text);
}

}  // namespace dashboard
