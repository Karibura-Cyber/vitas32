// Simple 2-sensor line follower.
//   Left sensor  -> analog channel 1
//   Right sensor -> analog channel 2
// digital() returns 1 when the sensor reads above the threshold (change
// VITAS_DIGITAL_THRESHOLD in vitas32.h). Here 1 = sensor is on the line.
// If it turns the wrong way, swap tl() and tr().
#include <vitas32.h>

const int SPEED = 60;

void setup() {
  oled.clear();
  oled.textCenter(24, "Press SW A");
  oled.show();
  wait_sw_a();
}

void loop() {
  int l = digital(1);
  int r = digital(2);

  if (l && r)       fd(SPEED);        // both on line: go straight
  else if (l)       tl(SPEED);        // line is on the left
  else if (r)       tr(SPEED);        // line is on the right
  else              fd(SPEED / 2);    // lost line: creep forward

  oled.clear();
  oled.text(0, 0, "Line follower");
  oled.text(0, 20, "L:%d (%4d)", l, analog(1));
  oled.text(0, 32, "R:%d (%4d)", r, analog(2));
  oled.show();

  if (sw_a()) { ao(); wait_sw_a(); }   // press SW A to pause / resume
}
