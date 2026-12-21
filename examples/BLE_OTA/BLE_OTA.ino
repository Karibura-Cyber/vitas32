// Upload new programs over Bluetooth (no USB cable needed).
//
// NHK Board package (Arduino IDE):
//   1. Tools > Bluetooth Upload: Enabled  (then every sketch with vitas32.h has it built in)
//   2. Upload this sketch once over USB.
//   3. Tools > Port > "VITAS32-01 (Bluetooth)", then press Upload as usual.
//
// Other board packages: Sketch > Export Compiled Binary, then tools/ble_ota.html in Chrome/Edge
// or: python tools/ble_ota.py BLE_OTA.ino.bin -n VITAS32-01
//
// During an upload the motors stop by themselves and the OLED shows the progress.
#include <vitas32.h>
#include <vitas_ota.h>    // not needed with Tools > Bluetooth Upload: Enabled, but harmless

void setup() {
  ble_ota("VITAS32-01");            // give every board its own name (optional with the menu)
  // ble_ota("VITAS32-01", "1234"); // password: only the web page and ble_ota.py can upload then
}

void loop() {
  oled.clear();
  oled.textSize(1);
  oled.text(0, 0, "Bluetooth upload");
  oled.text(0, 14, "name: VITAS32-01");
  oled.text(0, 28, "%s", ble_ota_connected() ? "connected" : "waiting...");
  oled.text(0, 42, "built " __TIME__);   // changes every compile: easy to see the new program
  oled.show();

  fd(40); sleep(500);             // the robot can keep working; an upload stops the motors
  ao();   sleep(500);
}
