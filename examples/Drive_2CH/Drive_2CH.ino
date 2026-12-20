// Drives a 2-motor robot (channels 1 and 2) through every movement.
// If a turn goes the wrong way, swap the motor wires or swap tl()/tr().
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
  step("fd");  fd(70);      sleep(1000);
  step("bk");  bk(70);      sleep(1000);
  step("sl");  sl(60);      sleep(800);
  step("sr");  sr(60);      sleep(800);
  step("tl");  tl(70);      sleep(800);
  step("tr");  tr(70);      sleep(800);
  step("fd2"); fd2(100, 50); sleep(1000);   // curve
  step("ao");  ao();        sleep(2000);
}
