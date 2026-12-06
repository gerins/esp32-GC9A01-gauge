#include "dashboard.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../config.h"
#include "fonts/fonts.h"
#include "theme.h"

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
constexpr uint32_t kConnected = 0x4ADE80;     // Link icon: OBD adapter answering (solid)
constexpr uint32_t kConnecting = 0x3B82F6;    // Link icon: trying to connect (pulsing)
constexpr uint32_t kAdapterOnly = 0xF59E0B;   // Link icon: adapter connected, car not answering (solid)
constexpr uint32_t kDisconnected = 0x4B5563;  // Link icon: not using the adapter (solid)
constexpr uint32_t kWarning = 0xF87171;       // Trouble code, RPM past redline
constexpr uint32_t kCruiseColor = 0xFACC15;     // Cruise (yellow): "CRUISE" pill text and the bottom arc...
constexpr uint32_t kCruiseBg = 0x3A300A;        // ...and the pill background
constexpr uint32_t kIdleSavedColor = 0x60A5FA;  // "IDLE SAVED" pill: text...
constexpr uint32_t kIdleSavedBg = 0x172554;     // ...and background
// Arc and ring colours are user settings: see theme.h (defaults) and applyColors().

/************************************************************************************
 *            Geometry (screen pixels, origin top-left, 240x240)
 *  LVGL angles: 0 = 3 o'clock, increasing clockwise (90 = 6 o'clock, 270 = 12 o'clock).
 ************************************************************************************/
constexpr int32_t kCenter = config::kScreenWidth / 2;

constexpr int32_t kEdgeDiameter = 232;
constexpr int32_t kEdgeWidth = 5;
// Each edge arc spans 70 degrees, centred on 12, 9, 3 and 6 o'clock.
constexpr int32_t kTopStart = 235, kTopEnd = 305;
constexpr int32_t kLeftStart = 145, kLeftEnd = 215;   // 145 = lower end
constexpr int32_t kRightStart = 325, kRightEnd = 35;  // 35 = lower end
constexpr int32_t kBottomStart = 55, kBottomEnd = 125;

constexpr int32_t kTopLabelY = 28, kBottomLabelY = 212;
constexpr int32_t kRpmY = 72, kRpmCaptionY = 104;
constexpr int32_t kLeftColumnX = 32, kRightColumnX = 208;  // Kept clear of the edge arcs
constexpr int32_t kColumnCaptionY = 96, kColumnValueY = 116, kColumnChipY = 136;

// Rings + their values form one group, centred horizontally.
constexpr int32_t kRingsX = 82, kRingsY = 158;
constexpr int32_t kRingWidth = 7;
constexpr int32_t kRingDiameters[] = {61, 45, 29};  // Throttle (outer), voltage, fuel trim (inner)
// Four value rows (MAP, throttle, fuel, voltage) beside the rings, sitting slightly above centre.
constexpr int32_t kStatX = 124, kStatFirstY = 130, kStatSpacing = 17;


/************************************************************************************
 *            Fonts
 ************************************************************************************/
// Montserrat Bold, pre-rendered into flash (see fonts/fonts.h): no RAM used for glyphs.
// To change a size, edit tools/make_fonts.ps1, re-run it, and update the names here.
const lv_font_t *const smallFont = &lv_font_montserrat_14;  // Built-in; also has the LV_SYMBOL_* icons
const lv_font_t *const rpmFont = &font_bold_53;
const lv_font_t *const valueFont = &font_bold_16;
const lv_font_t *const statFont = &font_bold_15;      // Numbers beside the rings
const lv_font_t *const unitFont = &font_bold_11;      // Units beside those numbers (%, V, km/L, L/h)
const lv_font_t *const arcLabelFont = &font_bold_14;  // "ADV" label (top) and the pills

/************************************************************************************
 *            Widgets
 ************************************************************************************/
lv_obj_t *mapEdge, *timingEdge, *intakeAirEdge;
lv_obj_t *coolantEdge;
lv_obj_t *rings[3];

lv_obj_t *mapLabel, *mapUnit, *timingLabel;  // mapUnit: smaller "kPa" after the MAP number
lv_obj_t *linkIcon;  // Bluetooth or WiFi symbol, matching the OBD adapter type
lv_obj_t *cruisePill, *cruiseLabel;  // Pill "CRUISE" while cruise holds the throttle, "IDLE SAVED" briefly after saving
lv_obj_t *rpmLabel, *rpmCaption;  // Caption shows "RPM", or the trouble code when the check engine light is on
lv_obj_t *coolantValue, *intakeAirValue;
lv_obj_t *voltStat, *trimStat, *throttleStat;
lv_obj_t *fuelStat;  // No ring; grey bullet
lv_obj_t *fuelUnit;  // "km/L" or "L/h", switches with speed
lv_obj_t *coolantCaption, *intakeAirCaption;  // "ENG" / "AIR", coloured like their arcs
lv_obj_t *ringBullets[3];                     // Bullets of the throttle, voltage and fuel trim rows

/************************************************************************************
 *            Helpers
 ************************************************************************************/
float toFraction(float value, float min, float max) {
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

// lv_label_set_text redraws even when the text is the same; this skips that.
void setTextIfChanged(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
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

// Left edge arc (coolant), filling upward, with two white ticks marking the optimum range.
void createCoolantEdge(lv_obj_t *parent) {
    coolantEdge = makeEdgeArc(parent, kLeftStart, kLeftEnd, kTrack, LV_ARC_MODE_NORMAL);  // Colour: applyColors()

    // Two short white ticks inside the arc marking the optimum range (thermostat open .. fan).
    // Created after the arc so they sit on top of the fill.
    static lv_point_precise_t tickPoints[2][2];  // LVGL keeps a pointer to these, so they must outlive the call
    const float tickTemps[2] = {config::kCoolantOptimumLow, config::kCoolantOptimumHigh};
    for (int i = 0; i < 2; i++) {
        const float degrees = kLeftStart + toFraction(tickTemps[i], config::kCoolantMin, config::kCoolantMax) * (kLeftEnd - kLeftStart);
        const float radians = degrees * 3.14159265f / 180;
        // Stays within the arc's width; 1 px in from each edge because the rounded line caps add ~1 px.
        const float inner = kEdgeDiameter / 2 - kEdgeWidth + 1;
        const float outer = kEdgeDiameter / 2 - 1;
        tickPoints[i][0].x = static_cast<lv_value_precise_t>(lroundf(kCenter + inner * cosf(radians)));
        tickPoints[i][0].y = static_cast<lv_value_precise_t>(lroundf(kCenter + inner * sinf(radians)));
        tickPoints[i][1].x = static_cast<lv_value_precise_t>(lroundf(kCenter + outer * cosf(radians)));
        tickPoints[i][1].y = static_cast<lv_value_precise_t>(lroundf(kCenter + outer * sinf(radians)));

        lv_obj_t *tick = lv_line_create(parent);
        lv_line_set_points(tick, tickPoints[i], 2);
        lv_obj_set_pos(tick, 0, 0);
        lv_obj_set_style_line_width(tick, 2, LV_PART_MAIN);
        lv_obj_set_style_line_color(tick, lv_color_hex(kTextPrimary), LV_PART_MAIN);
        lv_obj_set_style_line_rounded(tick, true, LV_PART_MAIN);
        lv_obj_set_clickable(tick, false);
    }
}

void setCoolantEdge(float fraction) {
    setArcFraction(coolantEdge, fraction);
}

// Rounded "chip" with a label inside, sized to its content.
lv_obj_t *makeChip(lv_obj_t *parent, const char *text) {
    lv_obj_t *chip = lv_obj_create(parent);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(chip, lv_color_hex(kChipBackground), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(chip, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(chip, 1, LV_PART_MAIN);
    lv_obj_set_clickable(chip, false);
    makeLabel(chip, smallFont, kTextSecondary, text);
    return chip;
}

// Side column: small coloured caption, value, unit chip. Returns the value label.
lv_obj_t *makeSideColumn(lv_obj_t *parent, int32_t x, const char *caption, lv_obj_t **captionOut, const char *unit) {
    *captionOut = makeLabel(parent, smallFont, kTextSecondary, caption);  // Colour set by applyColors()
    placeAt(*captionOut, x, kColumnCaptionY);

    lv_obj_t *value = makeLabel(parent, valueFont, kTextPrimary, "--");
    placeAt(value, x, kColumnValueY);

    placeAt(makeChip(parent, unit), x, kColumnChipY);
    return value;
}

// One row beside the rings: a coloured bullet, a number, and optionally a smaller unit after it
// (e.g. "82" + "kPa"). Returns the number label; the unit label goes to `unitOut` if given.
lv_obj_t *makeStatRow(lv_obj_t *parent, int32_t y, uint32_t color, const char *unit = nullptr, lv_obj_t **unitOut = nullptr,
                      lv_obj_t **bulletOut = nullptr) {
    lv_obj_t *bullet = makeLabel(parent, smallFont, color, LV_SYMBOL_BULLET);
    lv_obj_align(bullet, LV_ALIGN_TOP_LEFT, kStatX, y - 8);
    if (bulletOut != nullptr) *bulletOut = bullet;

    // Number and unit sit side by side, bottoms aligned so the unit lines up with the number's baseline.
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row, 1, LV_PART_MAIN);
    lv_obj_set_clickable(row, false);
    lv_obj_align(row, LV_ALIGN_TOP_LEFT, kStatX + 12, y - 9);

    lv_obj_t *value = makeLabel(row, statFont, kTextPrimary, "--");
    if (unit != nullptr) {
        lv_obj_t *unitLabel = makeLabel(row, unitFont, kTextPrimary, unit);
        lv_obj_set_style_translate_y(unitLabel, -1, LV_PART_MAIN);  // Smaller font has a smaller descender
        if (unitOut != nullptr) *unitOut = unitLabel;
    }
    return value;
}

void setOpacity(void *obj, int32_t opacity) { lv_obj_set_style_opa(static_cast<lv_obj_t *>(obj), static_cast<lv_opa_t>(opacity), LV_PART_MAIN); }

// Solid green = reading the car, solid orange = adapter connected but the car isn't answering
// (ignition off / not plugged in), pulsing blue = looking for the adapter, solid grey = not used.
void showConnection(bool connected, bool adapterOnly, bool connecting) {
    enum State : int8_t { kUnknown, kOff, kTrying, kAdapter, kOn };
    static State shown = kUnknown;
    const State state = connected ? kOn : (adapterOnly ? kAdapter : (connecting ? kTrying : kOff));
    if (state == shown) return;
    shown = state;

    lv_anim_delete(linkIcon, setOpacity);
    lv_obj_set_style_opa(linkIcon, LV_OPA_COVER, LV_PART_MAIN);
    const uint32_t color = state == kOn        ? kConnected
                           : state == kAdapter ? kAdapterOnly
                           : state == kTrying  ? kConnecting
                                               : kDisconnected;
    lv_obj_set_style_text_color(linkIcon, lv_color_hex(color), LV_PART_MAIN);

    if (state == kTrying) {
        // Fade out and back in, about once a second, until the state changes.
        lv_anim_t pulse;
        lv_anim_init(&pulse);
        lv_anim_set_var(&pulse, linkIcon);
        lv_anim_set_exec_cb(&pulse, setOpacity);
        lv_anim_set_values(&pulse, LV_OPA_COVER, LV_OPA_10);
        lv_anim_set_duration(&pulse, 500);
        lv_anim_set_reverse_duration(&pulse, 500);
        lv_anim_set_repeat_count(&pulse, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&pulse, lv_anim_path_ease_in_out);
        lv_anim_start(&pulse);
    }
}

bool faultShown = false;  // A trouble code is in the caption row: the cruise pill stays hidden
bool cruiseEngaged = false;  // Cruise holds the throttle: the bottom arc shows cruisePercent instead of load
int cruisePercent = 0;

// No fault: grey "RPM". Check engine light on: red warning icon + first code, e.g. "P0301 +1".
void showFault(uint8_t faultCount, const char *faultCode) {
    faultShown = faultCount > 0;
    char text[24];
    if (faultCount == 0) {
        snprintf(text, sizeof(text), "RPM");
    } else if (faultCount == 1) {
        snprintf(text, sizeof(text), LV_SYMBOL_WARNING " %s", faultCode);
    } else {
        snprintf(text, sizeof(text), LV_SYMBOL_WARNING " %s +%d", faultCode, faultCount - 1);
    }
    if (strcmp(lv_label_get_text(rpmCaption), text) == 0) return;

    const bool hasFault = faultCount > 0;
    lv_obj_set_style_text_font(rpmCaption, hasFault ? valueFont : smallFont, LV_PART_MAIN);
    lv_obj_set_style_text_color(rpmCaption, lv_color_hex(hasFault ? kWarning : kTextSecondary), LV_PART_MAIN);
    lv_label_set_text(rpmCaption, text);
}

void showRpm(int32_t rpm) {
    // Red past the redline.
    static int8_t shownRed = -1;
    const bool red = rpm >= config::kRpmRedline;
    if (shownRed != red) {
        shownRed = red;
        lv_obj_set_style_text_color(rpmLabel, lv_color_hex(red ? kWarning : kTextPrimary), LV_PART_MAIN);
    }

    // Round to the nearest step (e.g. 50) so the last digits don't flicker.
    const int32_t step = config::kRpmDisplayStep > 0 ? config::kRpmDisplayStep : 1;
    const int32_t rounded = (rpm + step / 2) / step * step;

    char text[12];
    snprintf(text, sizeof(text), "%ld", static_cast<long>(rounded));
    setTextIfChanged(rpmLabel, text);
}

}  // namespace

/************************************************************************************
 *            Public API
 ************************************************************************************/
void create(lv_obj_t *screen) {
    lv_obj_set_style_bg_color(screen, lv_color_hex(kBackground), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(screen, LV_SCROLLBAR_MODE_OFF);

    // Edge arcs. Right and bottom fill "backwards" so every arc fills from its lower/left end.
    // Arc, ring, caption and bullet colours are set at the end by applyColors().
    timingEdge = makeEdgeArc(screen, kTopStart, kTopEnd, kTrack, LV_ARC_MODE_NORMAL);
    createCoolantEdge(screen);
    intakeAirEdge = makeEdgeArc(screen, kRightStart, kRightEnd, kTrack, LV_ARC_MODE_REVERSE);
    mapEdge = makeEdgeArc(screen, kBottomStart, kBottomEnd, kTrack, LV_ARC_MODE_REVERSE);

    timingLabel = makeLabel(screen, arcLabelFont, kTextSecondary, "ADV --");
    placeAt(timingLabel, kCenter, kTopLabelY);
    // Bottom label: "45" with a smaller "kPa" after it, bottoms aligned, centred as a pair.
    lv_obj_t *mapRow = lv_obj_create(screen);
    lv_obj_remove_style_all(mapRow);
    lv_obj_set_size(mapRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(mapRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mapRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(mapRow, 2, LV_PART_MAIN);
    lv_obj_set_clickable(mapRow, false);
    // Always a grey pill (like the CC % and the °C chips), so the label reads the same in and out of cruise.
    lv_obj_set_style_bg_color(mapRow, lv_color_hex(kChipBackground), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(mapRow, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(mapRow, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(mapRow, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(mapRow, 1, LV_PART_MAIN);
    placeAt(mapRow, kCenter, kBottomLabelY);
    mapLabel = makeLabel(mapRow, &font_bold_16, kTextPrimary, "--");  // Also shows "CC 40%" during cruise
    mapUnit = makeLabel(mapRow, &font_bold_12, kTextPrimary, "kPa");  // font_bold_12 holds only these letters
    lv_obj_set_style_translate_y(mapUnit, -1, LV_PART_MAIN);  // Smaller font has a smaller descender

    // Big RPM
    rpmLabel = makeLabel(screen, rpmFont, kTextPrimary, "0");
    placeAt(rpmLabel, kCenter, kRpmY);

    // Row below it: "RPM" (or the trouble code) + WiFi icon for the OBD adapter.
    // A flex row keeps the pair centred when the caption text changes width.
    lv_obj_t *captionRow = lv_obj_create(screen);
    lv_obj_remove_style_all(captionRow);
    lv_obj_set_size(captionRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(captionRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(captionRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(captionRow, 6, LV_PART_MAIN);
    lv_obj_set_clickable(captionRow, false);
    placeAt(captionRow, kCenter, kRpmCaptionY);
    rpmCaption = makeLabel(captionRow, smallFont, kTextSecondary, "RPM");
    linkIcon = makeLabel(captionRow, smallFont, kDisconnected, OBD_USE_BLUETOOTH ? LV_SYMBOL_BLUETOOTH : LV_SYMBOL_WIFI);
    // Cruise pill sits right of the link icon: "CRUISE" while cruise holds the throttle.
    cruisePill = lv_obj_create(captionRow);
    lv_obj_remove_style_all(cruisePill);
    lv_obj_set_size(cruisePill, LV_SIZE_CONTENT, 17);  // 1 px shorter than the font line, so it clears the big RPM digits above
    lv_obj_set_style_bg_color(cruisePill, lv_color_hex(kCruiseBg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(cruisePill, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(cruisePill, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(cruisePill, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(cruisePill, 0, LV_PART_MAIN);
    lv_obj_set_style_translate_y(cruisePill, 1, LV_PART_MAIN);  // 1 px lower than the row, away from the RPM digits
    lv_obj_set_clickable(cruisePill, false);
    cruiseLabel = makeLabel(cruisePill, arcLabelFont, kCruiseColor, "");
    lv_obj_align(cruiseLabel, LV_ALIGN_LEFT_MID, 0, 0);  // The trimmed pixel is empty line space, not the letters
    lv_obj_set_hidden(cruisePill, true);

    // Side columns
    coolantValue = makeSideColumn(screen, kLeftColumnX, "ENG", &coolantCaption, "\xC2\xB0" "C");
    intakeAirValue = makeSideColumn(screen, kRightColumnX, "AIR", &intakeAirCaption, "\xC2\xB0" "C");

    // Concentric rings, full circles starting at 12 o'clock: throttle (outer), voltage, fuel trim (inner).
    // The value rows beside them follow the same order top to bottom (fuel sits third, with no ring).
    for (int i = 0; i < 3; i++) {
        rings[i] = makeArc(screen, kRingsX, kRingsY, kRingDiameters[i], kRingWidth, kTrack);
        lv_arc_set_rotation(rings[i], 270);
        lv_arc_set_bg_angles(rings[i], 0, 360);
    }
    // Fuel trim is centred on 0 at 12 o'clock: lean (+) fills clockwise, rich (-) anticlockwise.
    // Symmetrical mode fills from the middle of the track, so start the track at 6 o'clock.
    lv_arc_set_rotation(rings[2], 90);
    lv_arc_set_mode(rings[2], LV_ARC_MODE_SYMMETRICAL);
    throttleStat = makeStatRow(screen, kStatFirstY, kTrack, nullptr, nullptr, &ringBullets[0]);
    voltStat = makeStatRow(screen, kStatFirstY + kStatSpacing, kTrack, "V", nullptr, &ringBullets[1]);
    fuelStat = makeStatRow(screen, kStatFirstY + 2 * kStatSpacing, kTextSecondary, "L/h", &fuelUnit);
    trimStat = makeStatRow(screen, kStatFirstY + 3 * kStatSpacing, kTrack, "%", nullptr, &ringBullets[2]);

    applyColors(theme::current());
    show(VehicleData{});
}

void applyColors(const GaugeColors &c) {
    auto fill = [](lv_obj_t *arc, uint32_t color) { lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR); };
    auto text = [](lv_obj_t *label, uint32_t color) { lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN); };

    fill(timingEdge, c.timing);
    fill(mapEdge, cruiseEngaged ? kCruiseColor : c.map);
    fill(coolantEdge, c.coolant);
    fill(intakeAirEdge, c.intakeAir);
    text(coolantCaption, c.coolant);
    text(intakeAirCaption, c.intakeAir);

    const uint32_t ringColors[3] = {c.throttle, c.voltage, c.fuelTrim};
    for (int i = 0; i < 3; i++) {
        fill(rings[i], ringColors[i]);
        text(ringBullets[i], ringColors[i]);
    }
}

void showCruise(const cruise::Status &s) {
    cruiseEngaged = s.engaged;  // Used by show() for the bottom arc
    cruisePercent = s.percent;
    char text[24];
    uint32_t color = kCruiseColor, background = kCruiseBg;
    if (s.idleJustSaved) {
        snprintf(text, sizeof(text), LV_SYMBOL_OK " IDLE SAVED");
        color = kIdleSavedColor;
        background = kIdleSavedBg;
    } else if (s.engaged) {
        snprintf(text, sizeof(text), "CRUISE");  // Throttle position is already on the throttle ring
    } else {
        text[0] = '\0';
    }

    // Hidden while a trouble code is shown, so the caption row doesn't grow into the side columns.
    const bool visible = text[0] != '\0' && !faultShown;
    lv_obj_set_hidden(cruisePill, !visible);
    if (!visible) return;
    static uint32_t shownColor = 0;
    if (color != shownColor) {
        shownColor = color;
        lv_obj_set_style_text_color(cruiseLabel, lv_color_hex(color), LV_PART_MAIN);
        lv_obj_set_style_bg_color(cruisePill, lv_color_hex(background), LV_PART_MAIN);
    }
    setTextIfChanged(cruiseLabel, text);
}

void showWifiSearch(bool searching) {
    const char *symbol = (searching || !OBD_USE_BLUETOOTH) ? LV_SYMBOL_WIFI : LV_SYMBOL_BLUETOOTH;
    if (strcmp(lv_label_get_text(linkIcon), symbol) != 0) lv_label_set_text(linkIcon, symbol);
}

void show(const VehicleData &d) {
    char text[24];

    showConnection(d.obdConnected, d.adapterConnected, d.obdConnecting);
    showFault(d.faultCount, d.faultCode);
    showRpm(d.rpm);

    // Bottom: manifold pressure, or the cruise throttle percentage (arc in cruise yellow) while cruise holds.
    // The label is a grey pill either way: "45 kPa" or "CC 40%".
    static bool bottomShowsCruise = false;
    if (cruiseEngaged != bottomShowsCruise) {
        bottomShowsCruise = cruiseEngaged;
        const uint32_t color = cruiseEngaged ? kCruiseColor : theme::current().map;
        lv_obj_set_style_arc_color(mapEdge, lv_color_hex(color), LV_PART_INDICATOR);
        lv_obj_set_hidden(mapUnit, cruiseEngaged);  // "CC 40%" needs no unit
        lv_obj_set_style_text_font(mapLabel, cruiseEngaged ? &font_bold_15 : &font_bold_16, LV_PART_MAIN);  // CC 1 px smaller
    }
    if (cruiseEngaged) {
        setArcFraction(mapEdge, toFraction(cruisePercent, 0, 100));
        snprintf(text, sizeof(text), "CC %d%%", cruisePercent);
    } else {
        setArcFraction(mapEdge, toFraction(d.manifoldPressure, config::kMapMin, config::kMapMax));
        snprintf(text, sizeof(text), "%.0f", d.manifoldPressure);
    }
    setTextIfChanged(mapLabel, text);

    // Top: timing advance
    setArcFraction(timingEdge, toFraction(d.timingAdvance, config::kTimingMin, config::kTimingMax));
    snprintf(text, sizeof(text), "ADV %.0f\xC2\xB0", d.timingAdvance);
    setTextIfChanged(timingLabel, text);

    // Left: coolant
    setCoolantEdge(toFraction(d.coolantTemp, config::kCoolantMin, config::kCoolantMax));
    snprintf(text, sizeof(text), "%.0f", d.coolantTemp);
    setTextIfChanged(coolantValue, text);

    // Right: intake air
    setArcFraction(intakeAirEdge, toFraction(d.intakeAirTemp, config::kIntakeAirMin, config::kIntakeAirMax));
    snprintf(text, sizeof(text), "%.0f", d.intakeAirTemp);
    setTextIfChanged(intakeAirValue, text);

    // Rings, outer to inner: throttle, voltage, fuel trim
    setArcFraction(rings[2], toFraction(d.fuelTrim, -config::kFuelTrimRange, config::kFuelTrimRange));
    const long trim = lroundf(d.fuelTrim);
    snprintf(text, sizeof(text), trim > 0 ? "FT +%ld" : "FT %ld", trim);  // "FT +3" lean, "FT -4" rich
    setTextIfChanged(trimStat, text);

    setArcFraction(rings[0], toFraction(d.throttle, config::kThrottleMin, config::kThrottleMax));
    snprintf(text, sizeof(text), "%.0f%%", d.throttle);
    setTextIfChanged(throttleStat, text);

    setArcFraction(rings[1], toFraction(d.batteryVoltage, config::kVoltMin, config::kVoltMax));
    snprintf(text, sizeof(text), "%.1f", d.batteryVoltage);
    setTextIfChanged(voltStat, text);

    // Fuel: km/L while moving, L/h when (nearly) stopped. Coasting with fuel cut-off gives a
    // near-zero rate, so km/L is capped at 99.9.
    if (d.speedKmh >= config::kShowKmPerLAboveKmh) {
        const float kmPerL = d.fuelRateLph > 0.01f ? d.speedKmh / d.fuelRateLph : 99.9f;
        snprintf(text, sizeof(text), "%.1f", fminf(kmPerL, 99.9f));
        setTextIfChanged(fuelUnit, "km/L");
    } else {
        snprintf(text, sizeof(text), "%.1f", d.fuelRateLph);
        setTextIfChanged(fuelUnit, "L/h");
    }
    setTextIfChanged(fuelStat, text);
}

}  // namespace dashboard
