// vitas_wifi_ota.h - upload a new program over the board's OWN WiFi hotspot (no router needed)
//
//   #include <vitas32.h>      // that's all: vitas32.h includes this file and it starts by itself
//
// Optional, before #include <vitas32.h>:
//   #define VITAS_WIFI_NAME     "Robot1"     // hotspot name (default VITAS32-xxxx)
//   #define VITAS_WIFI_PASSWORD "12345678"   // 8+ characters (default: no password)
//
// #define VITAS_WIFI_OTA_AUTO 0 before #include <vitas32.h> turns it off.
//
// Every program that includes vitas32.h starts the hotspot on boot, so the NEXT upload
// is wireless too - you never write wifi_ota().
//
// The board makes its own WiFi network. It shows up in the WiFi list of any phone or computer,
// no home WiFi or router needed. Join it, then either:
//   - open http://192.168.4.1 in a browser (phone works too), pick the .bin and press Upload
//     (Arduino IDE: Sketch > Export Compiled Binary makes the .bin), or
//   - Arduino IDE: Tools > Port > "VITAS32-xxxx at 192.168.4.1" (network port), then Upload as usual.
//     If the network port doesn't appear, use the web page.
//
// While the computer is joined to the board's hotspot it has no internet; switch back afterwards.
//
// While an upload runs:
//   - all motors are held at 0
//   - the OLED shows the progress, and other tasks wait if they try to draw
//   - the board restarts into the new program when the upload is done
//   - if the upload fails or the connection drops, the old program carries on
//
// Functions
//   wifi_ota(name)              (optional) change the name while running
//   wifi_ota(name, password)    (optional) change name and password (8+ characters)
//   wifi_ota_busy()             true while an upload is running
//   wifi_ota_name()             the hotspot name
//   wifi_ota_clients()          number of phones/computers joined to the hotspot
//   wifi_ota_percent()          0-100 during an upload
//
// IMPORTANT: the new program must also #include <vitas32.h> (without VITAS_WIFI_OTA_AUTO 0), otherwise the next upload
// has to go over USB.  If your program calls WiFi.mode(WIFI_STA) it turns the hotspot off;
// use WiFi.mode(WIFI_AP_STA) instead.  Pick a partition scheme with OTA, e.g.
// "8M with spiffs (3MB APP/1.5MB SPIFFS)".  Works together with ble_ota() in the same sketch.
#ifndef VITAS_WIFI_OTA_H
#define VITAS_WIFI_OTA_H

#include <Arduino.h>

// vitas32.h turns sleep() into a macro; keep it away from the WiFi headers
#pragma push_macro("sleep")
#undef sleep
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include "esp_ota_ops.h"
#if __has_include("esp_mac.h")
#include "esp_mac.h"
#endif
#pragma pop_macro("sleep")

#include "vitas32.h"

#ifndef VITAS_WIFI_CHANNEL
#define VITAS_WIFI_CHANNEL 6
#endif

struct _VitasWifiOta {
  WebServer *web = nullptr;
  String name;
  String password;
  volatile bool busy = false;
  volatile bool done = false;
  bool screenLocked = false;
  uint32_t size = 0;
  uint32_t received = 0;
  int lastDrawn = -1;
  String error;
};
inline _VitasWifiOta &_vw() { static _VitasWifiOta o; return o; }

inline bool wifi_ota_busy()    { return _vw().busy; }
inline const char *wifi_ota_name() { return _vw().name.c_str(); }
inline int  wifi_ota_clients() { return WiFi.softAPgetStationNum(); }
inline int  wifi_ota_percent() {
  _VitasWifiOta &o = _vw();
  return (o.busy && o.size) ? (int)((uint64_t)o.received * 100 / o.size) : 0;
}

inline void _vw_screen(const char *line1, const char *line2, int percent) {
  _VitasWifiOta &o = _vw();
  if (!o.screenLocked) return;
  oled.clear();
  oled.textSize(1);
  oled.textCenter(4, "WIFI UPLOAD");
  oled.textCenter(22, "%s", line1);
  if (line2) oled.textCenter(34, "%s", line2);
  if (percent >= 0) oled.bar(4, VITAS_OLED_H - 14, 120, 10, percent, 100);
  oled.show();
}

inline void _vw_progress() {
  _VitasWifiOta &o = _vw();
  int p = wifi_ota_percent();
  if (p / 5 == o.lastDrawn) return;    // redraw every 5 %
  o.lastDrawn = p / 5;
  char line[24];
  snprintf(line, sizeof(line), "%d %%", p);
  _vw_screen("Receiving...", line, p);
}

inline void _vw_hold_robot() {
  _VitasWifiOta &o = _vw();
  _vitas_motor_hold() = true;
  AO();
  if (!o.screenLocked)
    o.screenLocked = xSemaphoreTakeRecursive(_vt_lock_handle(), pdMS_TO_TICKS(1000)) == pdTRUE;
  o.lastDrawn = -1;
}

inline void _vw_release_robot() {
  _VitasWifiOta &o = _vw();
  if (o.screenLocked) {
    oled.clear();
    oled.show();
    o.screenLocked = false;
    xSemaphoreGiveRecursive(_vt_lock_handle());
  }
  _vitas_motor_hold() = false;
}

inline void _vw_fail(const char *what) {
  _VitasWifiOta &o = _vw();
  o.error = String(what) + ": " + Update.errorString();
  if (o.busy) Update.abort();
  o.busy = false;
  _vw_screen("FAILED", what, -1);
  if (o.screenLocked) delay(800);
  _vw_release_robot();
}

inline uint32_t _vw_max_size() {
  const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
  return p ? p->size : 0;
}

// "VITAS32-" + the last 4 hex digits of the Bluetooth address: same name as ble_ota()
inline const char *_vw_default_name() {
  static char name[16];
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(name, sizeof(name), "VITAS32-%02X%02X", mac[4], mac[5]);
  return name;
}

static const char _vw_page[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="th"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>VITAS32 WiFi Upload</title>
<style>
body{margin:0;font:16px/1.5 system-ui,sans-serif;background:#f6f7f9;color:#1b1f24}
main{max-width:520px;margin:28px auto;padding:0 16px}
.card{background:#fff;border:1px solid #e3e6ea;border-radius:12px;padding:18px;margin-bottom:14px}
h1{font-size:22px;margin:0 0 4px}.sub{color:#667085;font-size:14px;margin:0 0 18px}
button{font:inherit;padding:10px 18px;border-radius:8px;border:0;background:#2563eb;color:#fff;margin-top:12px}
button:disabled{opacity:.45}input{font:inherit;width:100%}
progress{width:100%;height:14px;margin-top:12px}
#st{font-weight:600;margin-top:8px}.ok{color:#15803d}.bad{color:#b42318}
.info{font-size:14px;color:#667085;white-space:pre-line}
</style></head><body><main>
<h1>VITAS32 WiFi Upload</h1>
<p class="sub">อัปโหลดโปรแกรมใหม่ผ่าน WiFi ของบอร์ดเอง</p>
<div class="card"><div class="info" id="info">%INFO%</div></div>
<div class="card">
<input type="file" id="f" accept=".bin">
<button id="b" disabled>Upload</button>
<progress id="p" max="100" value="0"></progress>
<div id="st"></div>
<div class="info">Arduino IDE: Sketch &gt; Export Compiled Binary แล้วเลือกไฟล์ .bin
(ไม่ใช่ไฟล์ที่ลงท้าย .bootloader.bin / .partitions.bin / .merged.bin)</div>
</div>
<script>
const f=document.getElementById('f'),b=document.getElementById('b'),
p=document.getElementById('p'),st=document.getElementById('st');
const say=(t,c)=>{st.textContent=t;st.className=c||''};
f.onchange=()=>{b.disabled=!f.files.length;say('')};
b.onclick=()=>{
 const file=f.files[0];if(!file)return;
 if(/\.(bootloader|partitions|merged)\.bin$/.test(file.name)){say('ไฟล์นี้ไม่ใช่ตัวโปรแกรม เลือกไฟล์ .ino.bin','bad');return}
 b.disabled=true;f.disabled=true;say('กำลังส่ง...');
 const fd=new FormData();fd.append('firmware',file,file.name);
 const x=new XMLHttpRequest();
 x.open('POST','/update?size='+file.size);
 x.upload.onprogress=e=>{if(e.lengthComputable){const v=Math.round(e.loaded*100/e.total);p.value=v;say('กำลังส่ง... '+v+'%')}};
 x.onload=()=>{if(x.status==200){p.value=100;say('สำเร็จ! บอร์ดกำลังรีสตาร์ทเข้าโปรแกรมใหม่','ok')}
  else{say('ไม่สำเร็จ: '+x.responseText,'bad');b.disabled=false;f.disabled=false}};
 x.onerror=()=>{say('การเชื่อมต่อหลุด โปรแกรมเดิมยังทำงานอยู่ ลองใหม่อีกครั้ง','bad');b.disabled=false;f.disabled=false};
 x.send(fd);
};
</script></main></body></html>)HTML";

inline void _vw_restart_task(void *) {
  delay(1500);                          // let the browser get the answer first
  ESP.restart();
}

inline void _vw_setup_web() {
  _VitasWifiOta &o = _vw();
  o.web = new WebServer(80);
  WebServer &w = *o.web;

  w.on("/", HTTP_GET, []() {
    WebServer &w = *_vw().web;
    _VitasWifiOta &o = _vw();
    char info[320];
    snprintf(info, sizeof(info), "บอร์ด: %s\nโปรแกรมที่อยู่ในบอร์ด: build " __DATE__ " " __TIME__
             "\nขนาดโปรแกรมใหญ่สุด: %lu KB", o.name.c_str(), (unsigned long)(_vw_max_size() / 1024));
    String page = FPSTR(_vw_page);
    page.replace("%INFO%", info);
    w.send(200, "text/html; charset=utf-8", page);
  });

  w.on("/update", HTTP_POST,
    // after the whole file has arrived
    []() {
    WebServer &w = *_vw().web;
      _VitasWifiOta &o = _vw();
      if (o.done) {
        w.send(200, "text/plain", "OK");
        xTaskCreate(_vw_restart_task, "vitas_wota_rst", 2048, nullptr, 1, nullptr);
      } else {
        w.send(500, "text/plain", o.error.length() ? o.error : String("upload failed"));
      }
    },
    // each piece of the file
    []() {
    WebServer &w = *_vw().web;
      _VitasWifiOta &o = _vw();
      HTTPUpload &up = w.upload();
      if (up.status == UPLOAD_FILE_START) {
        if (o.done) return;
        if (o.busy) { Update.abort(); o.busy = false; }
        o.error = "";
        uint32_t size = w.hasArg("size") ? (uint32_t)w.arg("size").toInt() : 0;
        uint32_t maxSize = _vw_max_size();
        if (size > maxSize || maxSize == 0) {
          o.error = "program is " + String(size) + " bytes, only " + String(maxSize) +
                    " fit (pick a partition scheme with OTA)";
          return;
        }
        _vw_hold_robot();
        if (!Update.begin(size ? size : UPDATE_SIZE_UNKNOWN)) {
          o.busy = true;
          _vw_fail("begin");
          return;
        }
        o.size = size;
        o.received = 0;
        o.busy = true;
        _vw_screen("Receiving...", nullptr, 0);
      } else if (up.status == UPLOAD_FILE_WRITE) {
        if (!o.busy) return;
        if (Update.write(up.buf, up.currentSize) != up.currentSize) { _vw_fail("write"); return; }
        o.received += up.currentSize;
        _vw_progress();
      } else if (up.status == UPLOAD_FILE_END) {
        if (!o.busy) return;
        _vw_screen("Checking...", nullptr, 100);
        if (!Update.end(true)) { _vw_fail("verify"); return; }
        o.busy = false;
        o.done = true;                  // keep the motors held until the restart
        _vw_screen("Done!", "Restarting...", 100);
      } else if (up.status == UPLOAD_FILE_ABORTED) {
        if (o.busy) {
          Update.abort();
          o.busy = false;
          _vw_screen("Disconnected", "upload cancelled", -1);
          if (o.screenLocked) delay(800);
        }
        o.error = "connection lost";
        _vw_release_robot();
      }
    });

  w.onNotFound([]() {                   // any other address: go to the upload page
    WebServer &w = *_vw().web;
    w.sendHeader("Location", "http://192.168.4.1/");
    w.send(302, "text/plain", "");
  });
  w.begin();
}

inline void _vw_setup_arduino_ota() {
  _VitasWifiOta &o = _vw();
  ArduinoOTA.setHostname(o.name.c_str());
  if (o.password.length()) ArduinoOTA.setPassword(o.password.c_str());
  ArduinoOTA.onStart([]() {
    _VitasWifiOta &o = _vw();
    _vw_hold_robot();
    o.size = 0; o.received = 0; o.busy = true; o.error = "";
    _vw_screen("Receiving...", nullptr, 0);
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    _VitasWifiOta &o = _vw();
    o.size = total; o.received = done;
    _vw_progress();
  });
  ArduinoOTA.onEnd([]() {
    _VitasWifiOta &o = _vw();
    o.busy = false; o.done = true;
    _vw_screen("Done!", "Restarting...", 100);
  });
  ArduinoOTA.onError([](ota_error_t) {
    _VitasWifiOta &o = _vw();
    o.busy = false;
    _vw_screen("FAILED", nullptr, -1);
    if (o.screenLocked) delay(800);
    _vw_release_robot();
  });
  ArduinoOTA.begin();                   // also announces the board so the IDE lists it as a port
}

// only one start/rename at a time, and never while ArduinoOTA is being handled
inline SemaphoreHandle_t _vw_mutex() {
  static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
  return m;
}

inline void _vw_task(void *) {
  for (;;) {
    _vw().web->handleClient();
    xSemaphoreTakeRecursive(_vw_mutex(), portMAX_DELAY);
    ArduinoOTA.handle();
    xSemaphoreGiveRecursive(_vw_mutex());
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

inline void _vw_start_ap() {
  _VitasWifiOta &o = _vw();
  WiFi.enableAP(true);                  // keeps STA working if your program also uses WiFi
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(o.name.c_str(), o.password.length() ? o.password.c_str() : nullptr, VITAS_WIFI_CHANNEL);
  WiFi.setSleep(false);                 // faster, steadier upload
}

// rename = false: only start if not running yet (used by the automatic start)
inline void _vw_begin(const char *name, const char *password, bool rename) {
  _VitasWifiOta &o = _vw();
  xSemaphoreTakeRecursive(_vw_mutex(), portMAX_DELAY);
  if (o.web && !rename) { xSemaphoreGiveRecursive(_vw_mutex()); return; }

  String newName = (name && *name) ? name : (o.web ? o.name.c_str() : _vw_default_name());
  String newPass = password ? password : "";
  if (newPass.length() && newPass.length() < 8) {
    Serial.println("wifi_ota: password needs 8+ characters, starting without password");
    newPass = "";
  }

  if (o.web) {                          // already running: change name/password only
    if (newName != o.name || newPass != o.password) {
      o.name = newName;
      o.password = newPass;
      ArduinoOTA.end();
      _vw_start_ap();
      _vw_setup_arduino_ota();
    }
    xSemaphoreGiveRecursive(_vw_mutex());
    return;
  }

  o.name = newName;
  o.password = newPass;
  _vw_start_ap();
  _vw_setup_web();
  _vw_setup_arduino_ota();
  xTaskCreatePinnedToCore(_vw_task, "vitas_wota", 6144, nullptr, 2, nullptr, 0);
  esp_ota_mark_app_valid_cancel_rollback();
  xSemaphoreGiveRecursive(_vw_mutex());
}

// Not needed any more: the #include already starts everything.
// Call it in setup() only to change the name and/or password.
inline void wifi_ota(const char *name = nullptr, const char *password = nullptr) {
  _vw_begin(name, password, true);
}

// ---- automatic start ----
// Including this file is enough: the hotspot and the IDE network port start on every boot,
// before setup().  So every program you upload keeps wireless upload, without writing wifi_ota().
// Choose the name / password before #include <vitas32.h>:
//   #define VITAS_WIFI_NAME     "Robot1"
//   #define VITAS_WIFI_PASSWORD "12345678"
// #define VITAS_WIFI_OTA_AUTO 0 turns the automatic start off.
#ifndef VITAS_WIFI_OTA_AUTO
#define VITAS_WIFI_OTA_AUTO 1
#endif
#ifndef VITAS_WIFI_NAME
#define VITAS_WIFI_NAME nullptr
#endif
#ifndef VITAS_WIFI_PASSWORD
#define VITAS_WIFI_PASSWORD nullptr
#endif

inline void _vw_autostart_task(void *) {
  _vw_begin(VITAS_WIFI_NAME, VITAS_WIFI_PASSWORD, false);
  vTaskDelete(nullptr);
}

#if VITAS_WIFI_OTA_AUTO
// The ESP32 core calls init() once at boot, after flash/NVS are ready and before setup().
// weak: fine if this file is included in several .cpp files of one sketch
extern "C" __attribute__((weak)) void init(void) {
  _vw_mutex();                          // made here, before any task can race for it
  xTaskCreatePinnedToCore(_vw_autostart_task, "vitas_wifi", 8192, nullptr, 5, nullptr, 0);
}
#endif

// for a board package menu (Tools > WiFi Upload) - not needed when using the library alone
extern "C" __attribute__((weak)) void vitas32_wifi_autostart(void) {
  _vw_mutex();
  xTaskCreatePinnedToCore(_vw_autostart_task, "vitas_wifi", 8192, nullptr, 5, nullptr, 0);
}

#endif // VITAS_WIFI_OTA_H
