// vitas_ota.h - upload a new program over Bluetooth (BLE OTA) for vitas32 / ESP32-S3
//
//   #include <vitas32.h>
//   #include <vitas_ota.h>
//
//   void setup() {
//     ble_ota("VITAS32-01");            // Bluetooth name shown when you search
//     // ble_ota("VITAS32-01", "1234"); // same, but the upload needs password 1234
//   }
//
// NHK Board package: Tools > Bluetooth Upload: Enabled starts this by itself in every sketch
// that includes vitas32.h (name VITAS32-xxxx), and the board shows up in Tools > Port, so the
// normal Upload button sends the program over Bluetooth.
//
// Without the IDE: open tools/ble_ota.html in Chrome or Edge (or run tools/ble_ota.py),
// pick the .bin file (Arduino IDE: Sketch > Export Compiled Binary) and press Upload.
//
// While an upload runs:
//   - all motors are held at 0 (motor(), fd(), FD() ... cannot start them)
//   - the OLED shows the progress, and other tasks wait if they try to draw
//   - the board restarts by itself into the new program when the upload is done
//   - if the upload fails or Bluetooth disconnects, the old program carries on
//
// Functions
//   ble_ota()                start Bluetooth OTA, name VITAS32-xxxx (from the board's address)
//   ble_ota(name)            start Bluetooth OTA (call once in setup); renames if already started
//   ble_ota(name, password)  same, with a password
//   ble_ota_busy()           true while an upload is running
//   ble_ota_connected()      true while a computer/phone is connected
//   ble_ota_percent()        0-100 during an upload
//
// IMPORTANT: the new program must also call ble_ota(), otherwise the next upload
// has to go over USB again.  Pick a partition scheme with OTA (two app slots), for
// example "8M with spiffs (3MB APP/1.5MB SPIFFS)"; Bluetooth makes a program about
// 600 KB bigger, so 1.2 MB app slots can be too small.
//
// Protocol (for anyone writing their own uploader)
//   Service  c5a0f000-1d3b-4b6e-9a3e-5f2d0b7a1c00
//   CONTROL  c5a0f001-...  write + notify
//            write  01 <size u32 LE> <password bytes, optional>   begin
//                   02                                              end (verify, restart)
//                   03                                              abort
//            notify <status u8> <value u32 LE> <message text>
//                   10 READY (value = largest program size)  12 DONE (restarting)
//                   13 ABORTED   E1 wrong password  E2 cannot begin  E3 write failed
//                   E4 verify failed  E5 not started  E6 size mismatch
//   DATA     c5a0f002-...  write: the next bytes of the .bin, in order (up to 512 per write)
//   INFO     c5a0f003-...  read:  "vitas32|<name>|<build date time>|<max size>|<password 0/1>"
#ifndef VITAS_OTA_H
#define VITAS_OTA_H

#include <Arduino.h>
#if !defined(CONFIG_BT_ENABLED)
#error "vitas_ota.h needs Bluetooth: use an ESP32 board with Bluetooth enabled"
#endif

// vitas32.h turns sleep() into a macro; keep it away from the Bluetooth headers
#pragma push_macro("sleep")
#undef sleep
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <Update.h>
#include "esp_ota_ops.h"
#if __has_include("esp_mac.h")
#include "esp_mac.h"
#endif
#if defined(CONFIG_BLUEDROID_ENABLED)
#include "esp_gap_ble_api.h"
#endif
#pragma pop_macro("sleep")

#include "vitas32.h"

#define VITAS_OTA_SERVICE "c5a0f000-1d3b-4b6e-9a3e-5f2d0b7a1c00"
#define VITAS_OTA_CONTROL "c5a0f001-1d3b-4b6e-9a3e-5f2d0b7a1c00"
#define VITAS_OTA_DATA    "c5a0f002-1d3b-4b6e-9a3e-5f2d0b7a1c00"
#define VITAS_OTA_INFO    "c5a0f003-1d3b-4b6e-9a3e-5f2d0b7a1c00"

enum : uint8_t {
  VITAS_OTA_BEGIN = 0x01, VITAS_OTA_END = 0x02, VITAS_OTA_ABORT = 0x03,
  VITAS_OTA_READY = 0x10, VITAS_OTA_DONE = 0x12, VITAS_OTA_ABORTED = 0x13,
  VITAS_OTA_E_PASSWORD = 0xE1, VITAS_OTA_E_BEGIN = 0xE2, VITAS_OTA_E_WRITE = 0xE3,
  VITAS_OTA_E_VERIFY = 0xE4, VITAS_OTA_E_NOT_STARTED = 0xE5, VITAS_OTA_E_SIZE = 0xE6
};

struct _VitasOta {
  BLEServer *server = nullptr;
  BLECharacteristic *control = nullptr;
  BLECharacteristic *data = nullptr;
  BLECharacteristic *info = nullptr;
  String name;
  String password;
  volatile bool busy = false;
  volatile bool done = false;           // upload finished, restart is coming
  volatile bool connected = false;
  bool screenLocked = false;
  uint32_t size = 0;
  uint32_t received = 0;
  int lastDrawn = -1;
};
inline _VitasOta &_vo() { static _VitasOta o; return o; }

inline bool ble_ota_busy()      { return _vo().busy; }
inline bool ble_ota_connected() { return _vo().connected; }
inline int  ble_ota_percent() {
  _VitasOta &o = _vo();
  return (o.busy && o.size) ? (int)((uint64_t)o.received * 100 / o.size) : 0;
}

// largest program that fits in the other app slot
inline uint32_t _vo_max_size() {
  const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
  return p ? p->size : 0;
}

inline void _vo_notify(uint8_t status, uint32_t value = 0, const char *msg = nullptr) {
  _VitasOta &o = _vo();
  if (!o.control || !o.connected) return;
  uint8_t buf[5 + 120];
  buf[0] = status;
  buf[1] = value & 0xFF; buf[2] = (value >> 8) & 0xFF;
  buf[3] = (value >> 16) & 0xFF; buf[4] = (value >> 24) & 0xFF;
  size_t n = 5;
  if (msg) { size_t m = strlen(msg); if (m > 120) m = 120; memcpy(buf + 5, msg, m); n += m; }
  o.control->setValue(buf, n);
  o.control->notify();
}

inline void _vo_screen(const char *line1, const char *line2, int percent) {
  _VitasOta &o = _vo();
  if (!o.screenLocked) return;          // someone else holds the screen: skip drawing
  oled.clear();
  oled.textSize(1);
  oled.textCenter(4, "BLUETOOTH UPLOAD");
  oled.textCenter(22, "%s", line1);
  if (line2) oled.textCenter(34, "%s", line2);
  if (percent >= 0) oled.bar(4, VITAS_OLED_H - 14, 120, 10, percent, 100);
  oled.show();
}

// start of an upload: stop the motors and take the screen
inline void _vo_hold_robot() {
  _VitasOta &o = _vo();
  _vitas_motor_hold() = true;
  AO();
  // the screen lock is the same one lock()/oled.show() use, so other tasks that draw
  // simply wait until the upload ends.  Don't wait forever if a task keeps it.
  o.screenLocked = xSemaphoreTakeRecursive(_vt_lock_handle(), pdMS_TO_TICKS(1000)) == pdTRUE;
  o.lastDrawn = -1;
}

// upload failed / aborted: give everything back, the old program carries on
inline void _vo_release_robot() {
  _VitasOta &o = _vo();
  if (o.screenLocked) {
    oled.clear();
    oled.show();
    o.screenLocked = false;
    xSemaphoreGiveRecursive(_vt_lock_handle());
  }
  _vitas_motor_hold() = false;
}

inline void _vo_fail(uint8_t code, const char *what) {
  _VitasOta &o = _vo();
  char msg[110];
  snprintf(msg, sizeof(msg), "%s: %s", what, Update.errorString());
  if (o.busy) Update.abort();
  o.busy = false;
  _vo_screen("FAILED", what, -1);
  if (o.screenLocked) delay(800);       // let people read it
  _vo_release_robot();
  _vo_notify(code, o.received, msg);
}

inline void _vo_restart_task(void *) {
  delay(1500);                          // time for the DONE message to reach the computer
  ESP.restart();
}

class _VitasOtaControlCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    _VitasOta &o = _vo();
    const uint8_t *d = c->getData();
    size_t len = c->getLength();
    if (!d || len < 1) return;

    if (d[0] == VITAS_OTA_BEGIN) {
      if (o.done) return;               // already restarting into the new program
      if (o.busy) { Update.abort(); o.busy = false; _vo_release_robot(); }
      if (len < 5) { _vo_notify(VITAS_OTA_E_BEGIN, 0, "begin needs a size"); return; }
      uint32_t size = d[1] | (d[2] << 8) | (d[3] << 16) | ((uint32_t)d[4] << 24);
      String pw;
      for (size_t i = 5; i < len; i++) pw += (char)d[i];
      if (o.password.length() && pw != o.password) {
        _vo_notify(VITAS_OTA_E_PASSWORD, 0, "wrong password");
        return;
      }
      uint32_t maxSize = _vo_max_size();
      if (size == 0 || size > maxSize) {
        char msg[100];
        snprintf(msg, sizeof(msg), "program is %lu bytes, only %lu fit (partition scheme needs OTA)",
                 (unsigned long)size, (unsigned long)maxSize);
        _vo_notify(VITAS_OTA_E_BEGIN, maxSize, msg);
        return;
      }
      _vo_hold_robot();
      if (!Update.begin(size)) {
        o.busy = true;                  // so _vo_fail() calls abort
        _vo_fail(VITAS_OTA_E_BEGIN, "begin");
        return;
      }
      o.size = size;
      o.received = 0;
      o.busy = true;
      _vo_screen("Receiving...", nullptr, 0);
      _vo_notify(VITAS_OTA_READY, maxSize);
    }
    else if (d[0] == VITAS_OTA_END) {
      if (!o.busy) { _vo_notify(VITAS_OTA_E_NOT_STARTED, 0, "no upload running"); return; }
      if (o.received != o.size) {
        char msg[80];
        snprintf(msg, sizeof(msg), "got %lu of %lu bytes",
                 (unsigned long)o.received, (unsigned long)o.size);
        Update.abort();
        o.busy = false;
        _vo_release_robot();
        _vo_notify(VITAS_OTA_E_SIZE, o.received, msg);
        return;
      }
      _vo_screen("Checking...", nullptr, 100);
      if (!Update.end(true)) {          // checks the image and its SHA-256
        _vo_fail(VITAS_OTA_E_VERIFY, "verify");
        return;
      }
      o.busy = false;
      o.done = true;                    // keep motors held until the restart
      _vo_screen("Done!", "Restarting...", 100);
      _vo_notify(VITAS_OTA_DONE, o.received);
      xTaskCreate(_vo_restart_task, "vitas_ota_rst", 2048, nullptr, 1, nullptr);
    }
    else if (d[0] == VITAS_OTA_ABORT && !o.done) {
      if (o.busy) { Update.abort(); o.busy = false; _vo_screen("Cancelled", nullptr, -1); }
      _vo_release_robot();
      _vo_notify(VITAS_OTA_ABORTED, o.received);
    }
  }
};

class _VitasOtaDataCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    _VitasOta &o = _vo();
    if (!o.busy) { _vo_notify(VITAS_OTA_E_NOT_STARTED, 0, "send begin first"); return; }
    const uint8_t *d = c->getData();
    size_t len = c->getLength();
    if (!d || len == 0) return;
    if (o.received + len > o.size) { _vo_fail(VITAS_OTA_E_SIZE, "more data than the size"); return; }
    if (Update.write((uint8_t *)d, len) != len) { _vo_fail(VITAS_OTA_E_WRITE, "write"); return; }
    o.received += len;
    int p = ble_ota_percent();
    if (p / 5 != o.lastDrawn) {         // redraw every 5 %
      o.lastDrawn = p / 5;
      char line[24];
      snprintf(line, sizeof(line), "%d %%", p);
      _vo_screen("Receiving...", line, p);
    }
  }
};

class _VitasOtaServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { _vo().connected = true; }
  void onDisconnect(BLEServer *) override {
    _VitasOta &o = _vo();
    o.connected = false;
    if (o.busy) {                       // lost the connection in the middle: keep the old program
      Update.abort();
      o.busy = false;
      _vo_screen("Disconnected", "upload cancelled", -1);
      if (o.screenLocked) delay(800);
    }
    if (o.done) return;                 // restarting anyway
    _vo_release_robot();
    BLEDevice::startAdvertising();      // ready for the next try
  }
};

// only one ble_ota() at a time (the Tools menu start and setup() may overlap)
inline SemaphoreHandle_t _vo_mutex() {
  static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
  return m;
}

// "VITAS32-" + the last 4 hex digits of the board's Bluetooth address: different on every board
inline const char *_vo_default_name() {
  static char name[16];
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(name, sizeof(name), "VITAS32-%02X%02X", mac[4], mac[5]);
  return name;
}

inline void _vo_update_info() {
  _VitasOta &o = _vo();
  if (!o.info) return;
  char buf[128];
  snprintf(buf, sizeof(buf), "vitas32|%s|%s %s|%lu|%d", o.name.c_str(), __DATE__, __TIME__,
           (unsigned long)_vo_max_size(), o.password.length() ? 1 : 0);
  o.info->setValue((uint8_t *)buf, strlen(buf));
}

// Start Bluetooth OTA.  Call once in setup().
// With Tools > Bluetooth Upload: Enabled it has already started by itself (name VITAS32-xxxx);
// calling it again only changes the name and/or the password.
inline void ble_ota(const char *name = nullptr, const char *password = nullptr) {
  _VitasOta &o = _vo();
  xSemaphoreTakeRecursive(_vo_mutex(), portMAX_DELAY);
  if (!name || !*name) name = o.server ? o.name.c_str() : _vo_default_name();
  String newName = name;
  o.password = password ? password : "";

  if (o.server) {                       // already running: rename only
    if (newName != o.name) {
      o.name = newName;
#if defined(CONFIG_BLUEDROID_ENABLED)
      esp_ble_gap_set_device_name(o.name.c_str());
      if (!o.connected) { BLEDevice::stopAdvertising(); BLEDevice::startAdvertising(); }
#endif
    }
    _vo_update_info();
    xSemaphoreGiveRecursive(_vo_mutex());
    return;
  }
  o.name = newName;

  BLEDevice::init(o.name.c_str());
  BLEDevice::setMTU(517);               // bigger packets = faster upload
  o.server = BLEDevice::createServer();
  o.server->setCallbacks(new _VitasOtaServerCB());

  BLEService *svc = o.server->createService(VITAS_OTA_SERVICE);
  o.control = svc->createCharacteristic(VITAS_OTA_CONTROL,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_NOTIFY);
  o.control->addDescriptor(new BLE2902());
  o.control->setCallbacks(new _VitasOtaControlCB());

  o.data = svc->createCharacteristic(VITAS_OTA_DATA,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  o.data->setCallbacks(new _VitasOtaDataCB());

  o.info = svc->createCharacteristic(VITAS_OTA_INFO, BLECharacteristic::PROPERTY_READ);
  _vo_update_info();

  svc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(VITAS_OTA_SERVICE);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();

  // a new program that starts fine marks itself as good (matters only if rollback is on)
  esp_ota_mark_app_valid_cancel_rollback();
  xSemaphoreGiveRecursive(_vo_mutex());
}

// ---- Tools > Bluetooth Upload: Enabled (NHK Board) ----
// The board package defines VITAS32_BLE_UPLOAD=1 and its variant calls vitas32_ble_autostart()
// on every boot, before setup(). Bluetooth upload then works in every sketch that includes
// vitas32.h, without writing ble_ota().  #define VITAS_BLE_NAME "Robot1" (before the
// #include) to choose the name.
#if defined(VITAS32_BLE_UPLOAD) && VITAS32_BLE_UPLOAD
inline void _vo_autostart_task(void *) {
#ifdef VITAS_BLE_NAME
  ble_ota(VITAS_BLE_NAME);
#else
  ble_ota();
#endif
  vTaskDelete(nullptr);
}
// weak: fine even when vitas32.h is included in several .cpp files of one sketch
extern "C" __attribute__((weak)) void vitas32_ble_autostart(void) {
  _vo_mutex();                          // made here, before any other task can race for it
  xTaskCreatePinnedToCore(_vo_autostart_task, "vitas_ble", 8192, nullptr, 5, nullptr, 0);
}
#endif

#endif // VITAS_OTA_H
