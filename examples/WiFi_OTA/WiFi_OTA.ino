// Upload new programs over the board's OWN WiFi hotspot - no router, no shared WiFi.
//
//   1. Tools > Partition Scheme > "8M with spiffs (3MB APP/1.5MB SPIFFS)",
//      then upload this sketch once over USB.
//   2. On your computer, join the WiFi "VITAS32-xxxx" (name shown on the OLED).
//   3. Arduino IDE: Tools > Port > Network ports > "VITAS32-xxxx at 192.168.4.1",
//      then press Upload as usual (wait ~10 s after joining for the port to appear).
//      If the IDE asks for a password and you didn't set one, type anything.
//      No port? Open http://192.168.4.1 in a browser and upload the .bin from
//      Sketch > Export Compiled Binary instead.
//   Windows: if the upload says "No response from device", set the VITAS32 WiFi to
//      Private in Windows settings (or allow espota through the firewall).
//
// Every program with #include <vitas32.h> has this built in: the next upload is wireless again.
// (#define VITAS_WIFI_OTA_AUTO 0 before the #include turns it off.)
// During an upload the motors stop by themselves and the OLED shows the progress.

// #define VITAS_WIFI_NAME     "Robot1"     // optional: your own name
// #define VITAS_WIFI_PASSWORD "12345678"   // optional: password, 8+ characters
#include <vitas32.h>                      // wireless upload is already on

void setup() {
}

void loop() {
  oled.clear();
  oled.textSize(1);
  oled.text(0, 0, "WiFi upload");
  oled.text(0, 14, "join: %s", wifi_ota_name());
  oled.text(0, 28, "open 192.168.4.1");
  oled.text(0, 42, "joined: %d", wifi_ota_clients());
  oled.text(0, 54, "built " __TIME__);   // changes every compile: easy to see the new program
  oled.show();

  fd(40); sleep(500);                    // the robot keeps working; an upload stops the motors
  ao();   sleep(500);
}
