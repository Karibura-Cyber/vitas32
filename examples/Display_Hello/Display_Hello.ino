// Minimal OLED example: oled.text(x, y, format, ...), oled.show(), oled.clear().
#include <vitas32.h>

int counter = 0;

void setup() {
  // The display starts automatically on first use.
  // If nothing appears, check wiring and VITAS_OLED_SDA / VITAS_OLED_SCL / VITAS_OLED_ADDR.
}

void loop() {
  oled.clear();
  oled.text(0, 0, "Hello Vitas32!");
  oled.text(0, 16, "counter = %d", counter);
  oled.text(0, 28, "float   = %.2f", counter * 0.25);
  oled.text(0, 40, "hex     = 0x%04X", counter);
  oled.text(0, 52, "uptime  = %lu s", millis() / 1000);
  oled.show();

  counter++;
  sleep(250);
}
