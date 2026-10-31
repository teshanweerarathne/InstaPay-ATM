#include <Arduino.h>
#include <U8g2lib.h>

// ERM12864SBS-6 / ST7920, serial mode: LCD PSB -> GND.
// ESP32 and LCD must share GND.
// For a 5 V module, level-shift these four signals to 5 V.
U8G2_ST7920_128X64_F_SW_SPI lcd(
  U8G2_R0,
  18,  // Clock -> LCD E (pin 6)
  23,  // Data  -> LCD R/W (pin 5)
  5,   // CS    -> LCD RS (pin 4)
  4    // Reset -> LCD RST (pin 17)
);

void drawCentered(const char* text, int baselineY) {
  int x = (lcd.getDisplayWidth() - lcd.getStrWidth(text)) / 2;
  lcd.drawStr(x, baselineY, text);
}

void showMessage() {
  // On this white-on-blue LCD, cleared pixels form the dark-blue background
  // and set pixels form the bright, highly visible letters.
  lcd.clearBuffer();
  lcd.setDrawColor(1);
  lcd.setFont(u8g2_font_helvB24_tr);
  lcd.setFontMode(1);
  lcd.setFontPosBaseline();

  drawCentered("INSTAPRINT", 27);
  drawCentered("LCD READY", 59);
  lcd.sendBuffer();
}

void setup() {
  lcd.begin();
  lcd.setPowerSave(0);

  showMessage();
}

void loop() {
  delay(1000);  // Leave the test message on the display.
}
