#include <vitas32.h>

void setup() {
  wait_sw_a();
}

void loop() {
  fd(100); sleep(1000);
  ao();    sleep(1000);
}
