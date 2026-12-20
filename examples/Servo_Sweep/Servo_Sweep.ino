// Sweeps servo 1 from 0 to 180 degrees and back.
#include <vitas32.h>

void setup() {
}

void loop() {
  for (int a = 0; a <= 180; a += 2) {
    servo(1, a);
    oled.clear();
    oled.text(0, 0, "Servo 1");
    oled.textSize(2);
    oled.text(0, 24, "%3d deg", a);
    oled.textSize(1);
    oled.show();
    sleep(20);
  }
  for (int a = 180; a >= 0; a -= 2) {
    servo(1, a);
    oled.clear();
    oled.text(0, 0, "Servo 1");
    oled.textSize(2);
    oled.text(0, 24, "%3d deg", a);
    oled.textSize(1);
    oled.show();
    sleep(20);
  }
}
