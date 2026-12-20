// sw_a() is true while the button is pressed.
// Counts presses and shows the live button state on the OLED.
#include <vitas32.h>

int count = 0;
bool last = false;

void setup() {
  oled.clear();
  oled.textCenter(24, "Press SW A");
  oled.show();
  wait_sw_a();               // wait here until the button is pressed and released
}

void loop() {
  bool now = sw_a();
  if (now && !last) count++;  // count on the press edge
  last = now;

  oled.clear();
  oled.textSize(1);
  oled.text(0, 0, "Button example");
  oled.textSize(2);
  oled.text(0, 20, "Count:%d", count);
  oled.textSize(1);
  oled.text(0, 48, "SW A: %s", now ? "PRESSED" : "released");
  oled.show();
  sleep(20);
}
