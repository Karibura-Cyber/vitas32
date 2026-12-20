// Prints all 8 analog inputs (0-4095) to the Serial Monitor (115200 baud).
// Tip: set "USB CDC On Boot: Enabled" in the Tools menu to use Serial over USB.
#include <vitas32.h>

void setup() {
  Serial.begin(115200);
}

void loop() {
  for (int ch = 1; ch <= 8; ch++) {
    Serial.print(analog(ch));
    Serial.print('\t');
  }
  Serial.println();
  sleep(200);
}
