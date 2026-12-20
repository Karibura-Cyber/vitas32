// Potentiometer on analog channel 1 sets the angle of servo 1.
#include <vitas32.h>

void setup() {
}

void loop() {
  int angle = map(analog(1), 0, 4095, 0, 180);
  servo(1, angle);

  oled.clear();
  oled.text(0, 0, "Servo + Pot");
  oled.textSize(3);
  oled.text(0, 20, "%d", angle);
  oled.textSize(1);
  oled.bar(0, 54, 128, 10, angle, 180);
  oled.show();
  sleep(20);
}
