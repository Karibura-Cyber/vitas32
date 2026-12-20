// Task_Shared: three tasks working together through shared variables.
//
//   sensors() reads the potentiometer        -> writes 'speed'
//   button()  watches SW A                   -> flips 'running'
//   motors()  uses 'speed' and 'running'     -> drives the robot
//
// A normal global variable can get mixed up when two tasks use it at the same
// moment. shared<...> makes it safe: use it like a normal variable.
// (oled.text() understands shared values; for Serial.printf use speed.get())
#include <vitas32.h>

shared<int>  speed = 0;
shared<bool> running = false;
shared<int>  presses = 0;

void sensors() {
  speed = map(analog(1), 0, 4095, 0, 100);
  sleep(10);
}

void button() {
  wait_sw_a(false);               // waits for a press, without stopping the other tasks
  running = !running;
  presses++;
}

void motors() {
  if (running) fd(speed); else ao();
  sleep(10);
}

void setup() {
  task(sensors);
  task(button);
  task(motors);
}

void loop() {
  oled.clear();
  oled.text(0, 0,  "state  : %s", running ? "RUN" : "STOP");
  oled.text(0, 14, "speed  : %d", speed);
  oled.text(0, 28, "presses: %d", presses);
  oled.bar(0, 50, 128, 12, speed, 100);
  oled.show();
  sleep(50);
}
