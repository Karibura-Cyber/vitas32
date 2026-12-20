// Tests motor channels 1-4 one at a time: forward, backward, stop.
// Press SW A to start. Use this to check wiring and direction.
#include <vitas32.h>

void setup() {
  oled.clear();
  oled.textCenter(24, "Press SW A");
  oled.show();
  wait_sw_a();
}

void loop() {
  for (int ch = 1; ch <= 4; ch++) {
    oled.clear();
    oled.textSize(2);
    oled.text(0, 0, "Motor %d", ch);
    oled.textSize(1);
    oled.text(0, 24, "forward");
    oled.show();
    motor(ch, 60);  sleep(1000);

    oled.text(0, 36, "backward");
    oled.show();
    motor(ch, -60); sleep(1000);

    motor(ch, 0);   sleep(500);
  }
}
