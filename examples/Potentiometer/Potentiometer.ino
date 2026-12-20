// Potentiometer on analog channel 1 controls motor 1 speed (-100..100).
// Centre position = stop. The OLED shows the value and a bar.
#include <vitas32.h>

void setup() {
  wait_sw_a();
}

void loop() {
  int raw   = analog(1);                       // 0-4095
  int speed = map(raw, 0, 4095, -100, 100);
  if (abs(speed) < 8) speed = 0;               // dead zone around the middle

  motor(1, speed);

  oled.clear();
  oled.text(0, 0, "Potentiometer");
  oled.text(0, 16, "raw  : %4d", raw);
  oled.text(0, 28, "speed: %4d", speed);
  oled.bar(0, 48, 128, 12, raw, 4095);
  oled.show();
  sleep(30);
}
