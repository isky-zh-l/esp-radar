#ifndef RADAR01_LCD_ILI9341_H
#define RADAR01_LCD_ILI9341_H
/* ============================================================
   lcd_ili9341.h —— ILI9341（SPI，240×320）
   ------------------------------------------------------------
   这块屏只在 Wokwi 仿真里用，真机是 CO5300。
   接口三件套：lcdInit / lcdSetWindow / lcdPushPixels。
   ============================================================ */

#include <Arduino.h>
#include <SPI.h>

#ifndef LCD_W
#define LCD_W 240
#endif
#ifndef LCD_H
#define LCD_H 320
#endif

/* 引脚：右边是 GPIO 编号，注释是 XIAO 丝印 */
#define PIN_CS    1    // D0
#define PIN_DC    2    // D1
#define PIN_RST   4    // D3
#define PIN_SCK   7    // D8
#define PIN_MOSI  9    // D10

static const uint32_t LCD_SPI_HZ = 20000000;

/* 每条命令 / 每组数据各自拉一次 CS。
   Wokwi 的 ILI9341 模型在 CS 下降沿采样 DC 电平，
   如果把 CS 一直拉低（真屏可以），仿真器会把像素当成命令。 */
static inline void lcdCmd(uint8_t c) {
  digitalWrite(PIN_DC, LOW);
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(c);
  digitalWrite(PIN_CS, HIGH);
}

static inline void lcdData(const uint8_t *p, size_t n) {
  digitalWrite(PIN_DC, HIGH);
  digitalWrite(PIN_CS, LOW);
  SPI.writeBytes(p, n);
  digitalWrite(PIN_CS, HIGH);
}

static inline void lcdSetWindow(int x0, int y0, int x1, int y1) {
  uint8_t b[4];
  lcdCmd(0x2A);
  b[0] = x0 >> 8; b[1] = x0 & 0xFF; b[2] = x1 >> 8; b[3] = x1 & 0xFF;
  lcdData(b, 4);
  lcdCmd(0x2B);
  b[0] = y0 >> 8; b[1] = y0 & 0xFF; b[2] = y1 >> 8; b[3] = y1 & 0xFF;
  lcdData(b, 4);
  lcdCmd(0x2C);
}

/* 把一串 RGB565 推进已经设好的窗口（高字节在前） */
static inline void lcdPushPixels(const uint16_t *src, size_t count) {
  digitalWrite(PIN_DC, HIGH);
  digitalWrite(PIN_CS, LOW);
  const uint8_t *p = (const uint8_t *)src;
  size_t left = count * 2;
  while (left) {
    size_t chunk = left > 512 ? 512 : left;
    SPI.writeBytes((const uint8_t *)p, chunk);
    p += chunk;
    left -= chunk;
    yield();          /* 让出 CPU，否则仿真器里会触发任务看门狗复位 */
  }
  digitalWrite(PIN_CS, HIGH);
}

/* ILI9341 没有亮度控制（BL 接常亮） */
static inline void lcdSetBrightness(uint8_t level) { (void)level; }

struct LcdInitCmd { uint8_t cmd; uint8_t len; uint8_t data[15]; uint16_t waitMs; };

static const LcdInitCmd INIT_SEQ[] = {
    {0xEF, 3, {0x03, 0x80, 0x02}, 0},
    {0xCF, 3, {0x00, 0xC1, 0x30}, 0},
    {0xED, 4, {0x64, 0x03, 0x12, 0x81}, 0},
    {0xE8, 3, {0x85, 0x00, 0x78}, 0},
    {0xCB, 5, {0x39, 0x2C, 0x00, 0x34, 0x02}, 0},
    {0xF7, 1, {0x20}, 0},
    {0xEA, 2, {0x00, 0x00}, 0},
    {0xC0, 1, {0x23}, 0},
    {0xC1, 1, {0x10}, 0},
    {0xC5, 2, {0x3E, 0x28}, 0},
    {0xC7, 1, {0x86}, 0},
    {0x36, 1, {0x48}, 0},   /* 方向：竖屏 + BGR */
    {0x37, 1, {0x00}, 0},
    {0x3A, 1, {0x55}, 0},   /* RGB565 */
    {0xB1, 2, {0x00, 0x18}, 0},
    {0xB6, 3, {0x08, 0x82, 0x27}, 0},
    {0xF2, 1, {0x00}, 0},
    {0x26, 1, {0x01}, 0},
    {0xE0, 15, {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E,
                0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00}, 0},
    {0xE1, 15, {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31,
                0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F}, 0},
    {0x11, 0, {}, 120},
    {0x29, 0, {}, 20},
};

static inline void lcdInit() {
  pinMode(PIN_CS, OUTPUT);
  pinMode(PIN_DC, OUTPUT);
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  digitalWrite(PIN_DC, HIGH);

  digitalWrite(PIN_RST, HIGH); delay(5);
  digitalWrite(PIN_RST, LOW);  delay(20);
  digitalWrite(PIN_RST, HIGH); delay(120);

  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);
  SPI.beginTransaction(SPISettings(LCD_SPI_HZ, MSBFIRST, SPI_MODE0));

  lcdCmd(0x01);
  delay(120);

  for (size_t i = 0; i < sizeof(INIT_SEQ) / sizeof(INIT_SEQ[0]); i++) {
    lcdCmd(INIT_SEQ[i].cmd);
    if (INIT_SEQ[i].len) lcdData(INIT_SEQ[i].data, INIT_SEQ[i].len);
    if (INIT_SEQ[i].waitMs) delay(INIT_SEQ[i].waitMs);
  }
}

#endif /* RADAR01_LCD_ILI9341_H */
