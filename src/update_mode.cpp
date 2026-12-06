#include "update_mode.h"

#include <Arduino.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <lvgl.h>

#include "../config.h"
#include "dashboard.h"
#include "fonts/fonts.h"
#include "obd/obd_reader.h"
#include "theme.h"

namespace update_mode {
namespace {

enum class State { Checking, Active, Done };
State state = State::Done;
uint32_t checkStartMs = 0;
uint32_t leaveAtMs = 0;  // When set: leave update mode at this time (after "Save & show gauge")

WebServer server(80);
bool uploadAllowed = false;
lv_obj_t *statusLabel = nullptr;
lv_obj_t *updateScreen = nullptr;
lv_obj_t *dashboardScreen = nullptr;  // Shown again when leaving update mode

/************************************************************************************
 *            Update screen (replaces the dashboard while in update mode)
 ************************************************************************************/
lv_obj_t *makeText(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text, int32_t y) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(label, text);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, y);
    return label;
}

void showUpdateScreen(const char *address) {
    dashboardScreen = lv_screen_active();
    lv_obj_t *screen = lv_obj_create(nullptr);
    updateScreen = screen;
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x0B0C10), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(screen, LV_SCROLLBAR_MODE_OFF);

    makeText(screen, &lv_font_montserrat_14, 0x4ADE80, LV_SYMBOL_WIFI, -62);
    makeText(screen, &font_bold_16, 0xF2F2F2, "UPDATE MODE", -40);
    makeText(screen, &font_bold_11, 0x9CA3AF, "Open in a browser:", -14);
    makeText(screen, &font_bold_15, 0x60A5FA, address, 6);
    statusLabel = makeText(screen, &font_bold_14, 0xF2F2F2, "Waiting for upload", 46);

    lv_screen_load(screen);
}

void setStatus(const char *text, uint32_t color) {
    if (statusLabel == nullptr) return;
    lv_obj_set_style_text_color(statusLabel, lv_color_hex(color), LV_PART_MAIN);
    lv_label_set_text(statusLabel, text);
}

/************************************************************************************
 *            Web page: colours + firmware update
 ************************************************************************************/
const char kPageTop[] = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Engine gauge</title>
<style>
body{font-family:system-ui,sans-serif;max-width:420px;margin:32px auto;padding:0 16px;background:#0b0c10;color:#f2f2f2}
h1{font-size:20px}h2{font-size:16px;margin-top:32px}p{color:#9ca3af;line-height:1.5}
input[type=file],button{width:100%;margin:6px 0;padding:12px;font-size:16px;border-radius:8px;border:1px solid #2a2d33;background:#1f2329;color:#f2f2f2}
button{background:#3b82f6;border:0;font-weight:600}button.quiet{background:#1f2329;border:1px solid #2a2d33}
label{display:flex;align-items:center;gap:12px;margin:8px 0}
input[type=color]{width:52px;height:36px;padding:0;border:1px solid #2a2d33;border-radius:8px;background:none}
select{padding:8px;font-size:16px;border-radius:8px;border:1px solid #2a2d33;background:#1f2329;color:#f2f2f2}
progress{width:100%;height:14px}.msg{font-weight:600;color:#f2f2f2}
</style></head><body>
<h1>Engine gauge</h1>
<form id="colors">
<h2>Screen</h2>
)HTML";

const char kPageBottom[] = R"HTML(</form>
<button onclick="saveColors('exit')">Save &amp; show gauge</button>
<button class="quiet" onclick="saveColors('save')">Save only</button>
<button class="quiet" onclick="saveColors('reset')">Reset to defaults</button>
<p class="msg" id="cmsg"></p>
<p>Rotation changes as soon as you save. "Save &amp; show gauge" switches the gauge back to the
dashboard with the new settings; this page stops working then, so restart the gauge to return
to update mode.</p>

<h2>OBD adapter</h2>
<p>%ADAPTER%</p>
<button class="quiet" onclick="forgetAdapter()">Forget adapter</button>
<p class="msg" id="amsg"></p>

<h2>Firmware update</h2>
<p>In Arduino IDE: <b>Sketch &rarr; Export Compiled Binary</b>, then pick the
<code>esp32-GC9A01-gauge.ino.bin</code> file from the sketch's <code>build</code> folder
(not the <code>.bootloader.bin</code>, <code>.partitions.bin</code> or <code>.merged.bin</code>).</p>
<input type="file" id="file" accept=".bin">
<button onclick="upload()">Upload</button>
<progress id="bar" value="0" max="100"></progress>
<p class="msg" id="msg"></p>
<script>
function saveColors(action){
  var d=new URLSearchParams(new FormData(document.getElementById('colors')));d.append('action',action);
  var m=document.getElementById('cmsg');m.textContent='Saving...';
  fetch('/colors',{method:'POST',body:d}).then(function(r){return r.text();}).then(function(t){
    m.textContent=t;if(action=='reset')setTimeout(function(){location.reload();},800);
  }).catch(function(){m.textContent='Could not reach the gauge.';});
}
function forgetAdapter(){
  var m=document.getElementById('amsg');
  fetch('/forget-adapter',{method:'POST'}).then(function(r){return r.text();}).then(function(t){
    m.textContent=t;setTimeout(function(){location.reload();},1500);
  }).catch(function(){m.textContent='Could not reach the gauge.';});
}
function upload(){
  var f=document.getElementById('file').files[0],msg=document.getElementById('msg');
  if(!f){msg.textContent='Choose a .bin file first.';return;}
  var d=new FormData();d.append('firmware',f,f.name);
  var x=new XMLHttpRequest();x.open('POST','/update');
  x.upload.onprogress=function(e){if(e.lengthComputable)document.getElementById('bar').value=e.loaded*100/e.total;};
  x.onload=function(){msg.textContent=x.responseText;};
  x.onerror=function(){msg.textContent='Upload failed. Check the WiFi and try again.';};
  msg.textContent='Uploading... keep this page open.';x.send(d);
}
</script></body></html>)HTML";

// Builds the page with one colour picker per setting, pre-filled with the current colour.
void sendPage() {
    String page;
    page.reserve(sizeof(kPageTop) + sizeof(kPageBottom) + theme::kEntryCount * 120);
    page += kPageTop;

    // Rotation drop-down, current value selected
    page += "<label><select name=\"rotation\">";
    static const uint16_t kRotations[] = {0, 90, 180, 270};
    for (uint16_t degrees : kRotations) {
        char option[64];
        snprintf(option, sizeof(option), "<option value=\"%u\"%s>%u&deg;</option>", degrees,
                 degrees == theme::rotation() ? " selected" : "", degrees);
        page += option;
    }
    page += "</select>Rotation (turns the whole screen)</label>\n";

    // Demo values drop-down, current value selected
    page += "<label><select name=\"demo\">";
    static const char *const kDemoOptions[] = {"Off", "When the car isn't connected", "Always (no OBD)"};
    for (int i = 0; i < 3; i++) {
        char option[80];
        snprintf(option, sizeof(option), "<option value=\"%d\"%s>%s</option>", i,
                 i == static_cast<int>(theme::demoMode()) ? " selected" : "", kDemoOptions[i]);
        page += option;
    }
    page += "</select>Demo values</label>\n<h2>Colours</h2>\n";

    const GaugeColors &colors = theme::current();
    for (int i = 0; i < theme::kEntryCount; i++) {
        const theme::Entry &e = theme::kEntries[i];
        char row[160];
        snprintf(row, sizeof(row), "<label><input type=\"color\" name=\"%s\" value=\"#%06lX\">%s</label>\n", e.key,
                 static_cast<unsigned long>(colors.*e.field & 0xFFFFFF), e.label);
        page += row;
    }
    page += kPageBottom;

    // OBD adapter section: which address the gauge will try first.
    const String remembered = obd::rememberedAdapter();
    String adapter;
    if (remembered.length() > 0) {
        adapter = "Remembered adapter: <b>" + remembered + "</b>. The gauge connects to it first.";
    } else {
        adapter = String("No adapter remembered. The gauge tries <b>") +
                  (config::kObdBluetoothAddress[0] ? config::kObdBluetoothAddress : "none") +
                  "</b> from config.h, then scans for one.";
    }
    const char *protocol = obd::savedProtocolName();
    if (protocol[0]) {
        adapter += String("<br>Saved car protocol: <b>") + protocol + "</b>. Tried first; the others are still tried if it fails.";
    } else {
        adapter += "<br>No car protocol saved yet. It is saved after the first successful connection to the car.";
    }
    page.replace("%ADAPTER%", adapter);

    server.sendHeader("Connection", "close");
    server.send(200, "text/html", page);
}

// Only accept changes sent from this page itself, so another website open in your browser
// can't change the gauge (there is no login).
bool fromOwnPage() { return server.header("Origin") == String("http://") + server.header("Host"); }

void forgetAdapter() {
    server.sendHeader("Connection", "close");
    if (!fromOwnPage()) {
        server.send(403, "text/plain", "Refused: use the gauge's own page.");
        return;
    }
    obd::forgetAdapter();
    server.send(200, "text/plain", "Adapter and car protocol forgotten. Next start: the address in config.h first, then a scan.");
}

void saveColors() {
    server.sendHeader("Connection", "close");
    if (!fromOwnPage()) {
        server.send(403, "text/plain", "Refused: use the gauge's own page.");
        return;
    }
    const String action = server.arg("action");
    if (action == "reset") {
        theme::resetToDefaults();
        lv_display_set_rotation(lv_display_get_default(), theme::lvglRotation());
        server.send(200, "text/plain", "Default colours, rotation and demo setting restored.");
        return;
    }

    // Rotation applies straight away, so you can see it turn while on this page.
    const String rotation = server.arg("rotation");
    if (rotation.length() > 0) {
        theme::saveRotation(static_cast<uint16_t>(rotation.toInt()));
        lv_display_set_rotation(lv_display_get_default(), theme::lvglRotation());
    }

    // Demo values: takes effect on the dashboard (after "Save & show gauge" or a restart).
    const String demo = server.arg("demo");
    if (demo.length() == 1 && demo[0] >= '0' && demo[0] <= '2') {
        theme::saveDemoMode(static_cast<theme::DemoMode>(demo[0] - '0'));
    }

    GaugeColors colors = theme::current();
    for (int i = 0; i < theme::kEntryCount; i++) {
        const theme::Entry &e = theme::kEntries[i];
        const String value = server.arg(e.key);  // "#rrggbb"
        if (value.length() == 7 && value[0] == '#') colors.*e.field = strtoul(value.c_str() + 1, nullptr, 16);
    }
    theme::save(colors);

    if (action == "exit") {
        server.send(200, "text/plain", "Saved. The gauge is switching back to the dashboard.");
        leaveAtMs = millis() + 500;  // Give the reply time to reach the browser first
    } else {
        server.send(200, "text/plain", "Saved. They show on the gauge after \"Save & show gauge\" or a restart.");
    }
}

// Back to the normal gauge: WiFi off (frees RAM for Bluetooth), dashboard with the new colours.
void leaveUpdateMode() {
    Serial.println("Update: leaving update mode");
    server.stop();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    dashboard::applyColors(theme::current());
    if (dashboardScreen != nullptr) lv_screen_load(dashboardScreen);
    if (updateScreen != nullptr) lv_obj_delete(updateScreen);
    updateScreen = nullptr;
    statusLabel = nullptr;
    state = State::Done;
}

// Called once the whole upload has been received.
void finishUpload() {
    server.sendHeader("Connection", "close");
    if (!uploadAllowed) {
        server.send(403, "text/plain", "Upload refused: send the file from the gauge's own update page.");
        return;
    }
    if (Update.hasError()) {
        server.send(500, "text/plain", String("Update failed: ") + Update.errorString());
        setStatus("Update failed", 0xF87171);
        return;
    }
    server.send(200, "text/plain", "Done! The gauge is restarting with the new firmware.");
    setStatus("Done, restarting...", 0x4ADE80);
    lv_refr_now(nullptr);
    delay(800);
    ESP.restart();
}

// Called for each chunk of the uploaded file. The whole upload runs inside one
// server.handleClient() call, so the watchdog and the screen are serviced from here.
void receiveUpload() {
    HTTPUpload &upload = server.upload();
    esp_task_wdt_reset();

    if (upload.status == UPLOAD_FILE_START) {
        // No login: anyone on the same WiFi can update. Uploads are still only accepted from this
        // page itself, so another website open in your browser can't push firmware to the gauge.
        uploadAllowed = fromOwnPage();
        if (!uploadAllowed) return;
        Serial.printf("Update: receiving %s\n", upload.filename.c_str());
        setStatus("Receiving...", 0x60A5FA);
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
            // Most likely cause: the partition scheme has no OTA slot (e.g. "Huge APP").
            Serial.printf("Update: cannot start: %s\n", Update.errorString());
            setStatus("No OTA partition", 0xF87171);
        }
    } else if (uploadAllowed && upload.status == UPLOAD_FILE_WRITE) {
        if (Update.isRunning() && Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Serial.printf("Update: write failed: %s\n", Update.errorString());
        }
        static uint32_t lastScreenMs = 0;
        if (millis() - lastScreenMs > 300) {  // Show progress a few times a second
            lastScreenMs = millis();
            const size_t total = server.clientContentLength();
            char text[32];
            snprintf(text, sizeof(text), "Receiving %u%%", total ? static_cast<unsigned>(upload.totalSize * 100 / total) : 0u);
            setStatus(text, 0x60A5FA);
            lv_timer_handler();
        }
    } else if (uploadAllowed && upload.status == UPLOAD_FILE_END) {
        if (Update.isRunning() && Update.end(true)) {
            Serial.printf("Update: %u bytes written\n", static_cast<unsigned>(upload.totalSize));
        } else {
            Serial.printf("Update: failed: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        setStatus("Upload cancelled", 0xF87171);
    }
}

void startServer() {
    static const char *kHeaders[] = {"Origin", "Host"};
    server.collectHeaders(kHeaders, 2);
    server.on("/", HTTP_GET, sendPage);
    server.on("/colors", HTTP_POST, saveColors);
    server.on("/forget-adapter", HTTP_POST, forgetAdapter);
    server.on("/update", HTTP_POST, finishUpload, receiveUpload);
    server.begin();
}

}  // namespace

void begin(const char *ssid, const char *password) {
    if (config::kUpdateWifiTimeoutMs == 0) {
        state = State::Done;
        return;
    }
    Serial.printf("Update: looking for WiFi \"%s\"...\n", ssid);
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    checkStartMs = millis();
    state = State::Checking;
}

void loop() {
    switch (state) {
        case State::Checking:
            if (WiFi.status() == WL_CONNECTED) {
                const String address = "http://" + WiFi.localIP().toString();
                Serial.printf("Update: WiFi connected. Open %s to change colours or upload firmware\n", address.c_str());
                startServer();
                showUpdateScreen(address.c_str());
                state = State::Active;
            } else if (millis() - checkStartMs >= config::kUpdateWifiTimeoutMs) {
                Serial.println("Update: WiFi not found, starting normally");
                WiFi.disconnect(true);
                WiFi.mode(WIFI_OFF);  // Stops and de-initialises WiFi, giving its RAM back for Bluetooth
                state = State::Done;
            }
            break;
        case State::Active:
            server.handleClient();
            if (leaveAtMs != 0 && millis() >= leaveAtMs) leaveUpdateMode();
            break;
        case State::Done:
            break;
    }
}

bool isChecking() { return state == State::Checking; }
bool isActive() { return state == State::Active; }
bool isDone() { return state == State::Done; }

}  // namespace update_mode
