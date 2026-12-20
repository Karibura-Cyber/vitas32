// Everything together: a potentiometer sets the speed, SW A toggles run/stop,
// the OLED shows speed, run state and two sensor values.
#include <vitas32.h>

bool running = false;
bool last_sw = false;

void setup() {
}

void loop() {
  bool sw = sw_a();
  if (sw && !last_sw) running = !running;   // toggle on press
  last_sw = sw;

  int speed = map(analog(1), 0, 4095, 0, 100);

  if (running) fd(speed); else ao();

  oled.clear();
  oled.text(0, 0, "Robot dashboard");
  oled.text(0, 14, "state : %s", running ? "RUN" : "STOP");
  oled.text(0, 24, "speed : %d", speed);
  oled.text(0, 34, "ch2   : %4d", analog(2));
  oled.text(0, 44, "ch3   : %4d", analog(3));
  oled.bar(0, 54, 128, 9, speed, 100);
  oled.show();
  sleep(20);
}
