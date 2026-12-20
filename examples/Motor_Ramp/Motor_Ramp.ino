// Smoothly ramps motor 1 from 0 to 100, down to -100 and back to 0.
#include <vitas32.h>

void setup() {
  wait_sw_a();
}

void show_speed(int s) {
  oled.clear();
  oled.text(0, 0, "Motor 1 speed");
  oled.textSize(2);
  oled.text(0, 16, "%d", s);
  oled.textSize(1);
  oled.bar(0, 48, 128, 12, s + 100, 200);
  oled.show();
}

void loop() {
  for (int s = 0; s <= 100; s += 2)  { motor(1, s); show_speed(s); sleep(40); }
  for (int s = 100; s >= -100; s -= 2) { motor(1, s); show_speed(s); sleep(40); }
  for (int s = -100; s <= 0; s += 2) { motor(1, s); show_speed(s); sleep(40); }
  sleep(1000);
}
