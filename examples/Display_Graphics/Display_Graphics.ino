// Shows the drawing functions: line, rect, fillRect, circle, fillCircle, bar, text sizes.
#include <vitas32.h>

void setup() {
}

void loop() {
  // Page 1: shapes
  oled.clear();
  oled.text(0, 0, "Shapes");
  oled.rect(0, 12, 40, 24);
  oled.fillRect(46, 12, 30, 24);
  oled.circle(100, 24, 12);
  oled.fillCircle(20, 54, 8);
  oled.line(40, 40, 127, 63);
  oled.show();
  sleep(2000);

  // Page 2: text sizes
  oled.clear();
  oled.textSize(1); oled.text(0, 0,  "Size 1");
  oled.textSize(2); oled.text(0, 12, "Size 2");
  oled.textSize(3); oled.text(0, 30, "Size 3");
  oled.textSize(1);
  oled.show();
  sleep(2000);

  // Page 3: progress bars
  for (int p = 0; p <= 100; p += 5) {
    oled.clear();
    oled.text(0, 0, "Loading %d%%", p);
    oled.bar(0, 20, 128, 14, p, 100);
    oled.bar(0, 44, 128, 14, 100 - p, 100);
    oled.show();
    sleep(60);
  }

  // Page 4: invert display
  oled.clear();
  oled.textCenter(24, "Invert!");
  oled.show();
  oled.invert(true);  sleep(800);
  oled.invert(false); sleep(800);
}
