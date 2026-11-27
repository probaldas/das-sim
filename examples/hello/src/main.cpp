#include <M5Unified.h>

void setup() {
  M5.begin();
  auto& d = M5.Display;
  d.fillScreen(TFT_BLACK);
  d.fillCircle(d.width() / 2, d.height() / 2, 120, TFT_ORANGE);
  d.setTextColor(TFT_WHITE);
  d.setTextDatum(middle_center);
  d.setFont(&fonts::FreeSansBold24pt7b);
  d.drawString("DasSim", d.width() / 2, 60);
  d.setFont(&fonts::FreeSans12pt7b);
  d.drawString("tap, or press A / B / P", d.width() / 2, d.height() - 70);
}

void loop() {
  M5.update();
  auto t = M5.Touch.getDetail();
  if (t.isPressed()) M5.Display.fillCircle(t.x, t.y, 8, TFT_CYAN);
  if (M5.BtnA.wasClicked()) printf("yellow (A)\n");
  if (M5.BtnB.wasClicked()) printf("blue (B)\n");
  if (M5.BtnPWR.wasClicked()) printf("power\n");
  M5.delay(10);
}
