
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <U8g2lib.h>

// OLED 1: Hardware I2C
TwoWire I2C_1 = TwoWire(0);
Adafruit_SSD1306 oled1(128, 64, &I2C_1, -1);

// OLED 2: Second hardware I2C controller
TwoWire I2C_2 = TwoWire(1);
Adafruit_SSD1306 oled2(128, 64, &I2C_2, -1);

// OLED 3: Software I2C
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled3(
  U8G2_R0,
  33,  // SCL
  32,  // SDA
  U8X8_PIN_NONE
);

void setup() {
  Serial.begin(115200);

  // Initialize OLED 1
  I2C_1.begin(21, 22, 400000);

  oled1.begin(SSD1306_SWITCHCAPVCC, 0x3C);

  //Failure message for OLED 1
  if (!oled1.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED 1 failed to start - check wiring");
  }

  oled1.clearDisplay();
  oled1.setTextColor(SSD1306_WHITE);
  oled1.setTextSize(2);
  oled1.setCursor(0, 20);
  oled1.println("OLED 1");
  oled1.display();

  // Initialize OLED 2
  I2C_2.begin(18, 19, 400000);

  oled2.begin(SSD1306_SWITCHCAPVCC, 0x3C);

  //Failure message for OLED 2
  if (!oled2.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED 2 failed to start - check wiring");
  }

  oled2.clearDisplay();
  oled2.setTextColor(SSD1306_WHITE);
  oled2.setTextSize(2);
  oled2.setCursor(0, 20);
  oled2.println("OLED 2");
  oled2.display();

  // Initialize OLED 3
  oled3.setI2CAddress(0x3C * 2);
  oled3.begin();
  oled3.clearBuffer();
  oled3.setFont(u8g2_font_ncenB14_tr);
  oled3.drawStr(0, 30, "OLED 3");
  oled3.sendBuffer();

  delay(2000);
}

void loop() {

  // Update OLED 1
  oled1.clearDisplay();
  oled1.setCursor(0, 20);
  oled1.println("HELLO");
  oled1.display();

  // Update OLED 2
  oled2.clearDisplay();
  oled2.setCursor(0, 20);
  oled2.println("ESP32");
  oled2.display();

  // Update OLED 3
  oled3.clearBuffer();
  oled3.drawStr(0, 30, "WORLD");
  oled3.sendBuffer();

  delay(500);
}
