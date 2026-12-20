// Live view of all 8 analog inputs as bars on the OLED.
#include <vitas32.h>

void setup() {
}

void loop() {
  oled.clear();
  for (int ch = 1; ch <= 8; ch++) {
    int v = analog(ch);
    int y = (ch - 1) * 8;
    oled.text(0, y, "%d", ch);
    oled.bar(10, y, 80, 7, v, 4095);
    oled.text(94, y, "%4d", v);
  }
  oled.show();
  sleep(50);
}
