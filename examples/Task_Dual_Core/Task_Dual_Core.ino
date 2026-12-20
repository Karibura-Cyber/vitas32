// Task_Dual_Core: use both cores of the ESP32-S3.
//
//   core 1 : follow the line as fast and as steadily as possible (every 5 ms)
//   core 0 : draw the screen (slow I2C work that must not disturb the robot)
//
// task(fn, 0) runs fn on core 0, task(fn, 1) on core 1, task(fn) on any free core.
// shared<int> variables can be used by tasks on both cores safely.
#include <vitas32.h>

shared<int> left  = 0;      // sensor values, written by follow(), shown by screen()
shared<int> right = 0;
shared<int> rounds = 0;     // how many control rounds per second

void follow() {
  int l = analog(1);
  int r = analog(2);
  left = l;
  right = r;

  int error = (l - r) / 40;          // simple proportional control
  fd2(50 + error, 50 - error);

  rounds++;
  every(5);                          // run exactly every 5 ms = 200 times per second
}

void screen() {
  oled.clear();
  oled.text(0, 0,  "follow on core 1");
  oled.text(0, 12, "screen on core %d", core_id());
  oled.text(0, 28, "L %4d   R %4d", left, right);
  oled.text(0, 44, "%d rounds/s", rounds);
  oled.show();
  rounds = 0;
  sleep(1000);
}

void setup() {
  Serial.begin(115200);
  wait_sw_a();
  task(follow, 1);
  task(screen, 0);
}

void loop() {
  if (sw_a()) {        // press SW A to print the task table to Serial
    task_list();
    wait_sw_a(false);
  }
  sleep(20);
}
