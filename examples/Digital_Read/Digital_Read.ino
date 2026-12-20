// digital(ch) returns 1 when the analog reading is above the threshold
// (VITAS_DIGITAL_THRESHOLD in vitas32.h), otherwise 0.
#include <vitas32.h>

void setup() {
  Serial.begin(115200);
}

void loop() {
  for (int ch = 1; ch <= 8; ch++) {
    Serial.print(digital(ch));
    Serial.print(' ');
  }
  Serial.println();
  sleep(200);
}
