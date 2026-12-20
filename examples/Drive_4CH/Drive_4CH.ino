// Drives a 4-motor robot (channels 1-4) through every movement.
#include <vitas32.h>

void step(const char *name) {
  oled.clear();
  oled.textSize(2);
  oled.text(0, 20, "%s", name);
  oled.show();
}

void setup() {
  wait_sw_a();
}

void loop() {
  step("FD");  FD(70);       sleep(1000);
  step("BK");  BK(70);       sleep(1000);
  step("SL");  SL(60);       sleep(800);
  step("SR");  SR(60);       sleep(800);
  step("TL");  TL(70);       sleep(800);
  step("TR");  TR(70);       sleep(800);
  step("FD2"); FD2(100, 50); sleep(1000);
  step("AO");  AO();         sleep(2000);
}
