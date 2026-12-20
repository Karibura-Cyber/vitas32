// Task_Pause_Resume: switch a task off and on while the program runs.
//
//   task_pause(dance)   freeze it      task_resume(dance)  carry on
//   task_stop(dance)    end it         task(dance)         start it again
//
// task_pause() and task_stop() end the task's current round straight away
// (its sleeps are skipped) and only return when the task has really stopped.
// So the ao() right after them is always the last word: the motors stay off.
#include <vitas32.h>

void dance() {
  sl(70); sleep(600);
  sr(70); sleep(600);
  fd(70); sleep(400);
  bk(70); sleep(400);
}

void setup() {
  task(dance);
}

void loop() {
  wait_sw_a(false);
  if (task_running(dance)) {
    task_pause(dance);
    ao();
  } else {
    task_resume(dance);
  }
  oled.clear();
  oled.textSize(2);
  oled.textCenter(24, task_running(dance) ? "DANCE" : "PAUSED");
  oled.textSize(1);
  oled.show();
}
