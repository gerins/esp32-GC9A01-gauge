#include "update_mode.h"

#include <Arduino.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <lvgl.h>

#include "../config.h"
#include "fonts/fonts.h"

namespace update_mode {
namespace {

enum class State { Checking, Active, Done };
State state = State::Done;
uint32_t checkStartMs = 0;

WebServer server(80);
bool uploadAllowed = false;
lv_obj_t *statusLabel = nullptr;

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
    lv_obj_t *screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x0B0C10), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(screen, LV_SCROLLBAR_MODE_OFF);

    makeText(screen, &lv_font_montserrat_14, 0x4ADE80, LV_SYMBOL_WIFI, -62);
    makeText(screen, &font_bold_16, 0xF2F2F2, "UPDATE MODE", -40);
    makeText(screen, &font_bold_11, 0x9CA3AF, "Open in a browser:", -14);
    makeText(screen, &font_bold_15, 0x60A5FA, address, 6);
    char alternative[48];
    snprintf(alternative, sizeof(alternative), "or http://%s.local", config::kUpdateHostname);
    makeText(screen, &font_bold_11, 0x9CA3AF, alternative, 26);
    statusLabel = makeText(screen, &font_bold_14, 0xF2F2F2, "Waiting for upload", 56);

    lv_screen_load(screen);
}

void setStatus(const char *text, uint32_t color) {
    if (statusLabel == nullptr) return;
    lv_obj_set_style_text_color(statusLabel, lv_color_hex(color), LV_PART_MAIN);
    lv_label_set_text(statusLabel, text);
}

/************************************************************************************
 *            Web page
 ************************************************************************************/
const char kPage[] = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Gauge update</title>
<style>
body{font-family:system-ui,sans-serif;max-width:420px;margin:40px auto;padding:0 16px;background:#0b0c10;color:#f2f2f2}
h1{font-size:20px}p{color:#9ca3af;line-height:1.5}
input,button{width:100%;margin:8px 0;padding:12px;font-size:16px;border-radius:8px;border:1px solid #2a2d33;background:#1f2329;color:#f2f2f2}
button{background:#3b82f6;border:0;font-weight:600}
progress{width:100%;height:14px}#msg{font-weight:600}
</style></head><body>
<h1>Engine gauge firmware update</h1>
<p>In Arduino IDE: <b>Sketch &rarr; Export Compiled Binary</b>, then pick the
<code>esp32-GC9A01-gauge.ino.bin</code> file from the sketch's <code>build</code> folder
(not the <code>.bootloader.bin</code>, <code>.partitions.bin</code> or <code>.merged.bin</code>).</p>
<input type="file" id="file" accept=".bin">
<button onclick="upload()">Upload</button>
<progress id="bar" value="0" max="100"></progress>
<p id="msg"></p>
<script>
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
        const String expectedOrigin = String("http://") + server.header("Host");
        uploadAllowed = server.header("Origin") == expectedOrigin;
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
    server.on("/", HTTP_GET, []() {
        server.sendHeader("Connection", "close");
        server.send(200, "text/html", kPage);
    });
    server.on("/update", HTTP_POST, finishUpload, receiveUpload);
    server.begin();

    if (MDNS.begin(config::kUpdateHostname)) MDNS.addService("http", "tcp", 80);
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
                Serial.printf("Update: WiFi connected. Open %s (or http://%s.local) to upload firmware\n", address.c_str(), config::kUpdateHostname);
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
            break;
        case State::Done:
            break;
    }
}

bool isChecking() { return state == State::Checking; }
bool isActive() { return state == State::Active; }
bool isDone() { return state == State::Done; }

}  // namespace update_mode
