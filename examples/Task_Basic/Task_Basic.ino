// Task_Basic: two things at the same time, with no millis() tricks.
//
// A task is just a function. task(name) starts it, and it then repeats
// forever by itself, exactly like loop(). Each task has its own sleep(),
// so a long sleep in one task never slows down the others.
#include <vitas32.h>

// task 1: wiggle the servo
void wave() {
  servo(1, 30);  sleep(400);
  servo(1, 150); sleep(400);
}

// task 2: drive forward and back
void drive() {
  fd(60); sleep(1500);
  bk(60); sleep(1500);
}

void setup() {
  wait_sw_a();     // press SW A to start
  task(wave);
  task(drive);
}

// loop() is a task too: it keeps running next to wave() and drive()
void loop() {
  oled.clear();
  oled.text(0, 0, "Two tasks running");
  oled.text(0, 16, "time: %lu s", millis() / 1000);
  oled.show();
  sleep(200);
}
