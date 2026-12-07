#ifndef RADAR01_LCD_CO5300_H
#define RADAR01_LCD_CO5300_H
/* ============================================================
   lcd_co5300.h —— CO5300（QSPI，480×480 AMOLED）
   ------------------------------------------------------------
   ⚠ 状态：**代码结构已完成，但屏还没到手，没有上电验证过**。
   接上真屏后按下面两步跑通，再改 config.h 的 LCD_PANEL_CO5300 = 1：

     1. 先跑通"点亮"：lcdInit() 之后刷纯色，看有没有像素；
     2. 再核对颜色顺序：红/绿/蓝三张图，如果红蓝反了，
        改 co5300Init() 里 0x36(MADCTL) 的 0x08 位（BGR）或颜色顺序。

   引脚按 radar-01_硬件信息汇总.md 的 4.1 节推荐映射（31 pin FPC）：
     CS=GPIO1  SCLK=GPIO7  D0=GPIO8  D1=GPIO9  D2=GPIO2  D3=GPIO3  RST=GPIO4
   注意 GPIO3 是 strapping 脚，屏端上电瞬间必须是高阻（见该文档 P0 风险 #1）。

   QSPI 传输用 ESP-IDF 的 esp_lcd 面板 IO：
     - 命令走 32 bit（opcode 0x02 + 8 bit DCS 命令）
     - 像素走 opcode 0x32，4 线并发
   这是 SH8601 / CO5300 这一代 QSPI AMOLED 的通行做法；
   **初始化表里的 gamma / VCOM 必须换成模组厂给的那一份**，
   照抄别的屏会偏色甚至烧屏（这是 0x53/0x51 之前必须先写 BCTRL 的原因）。
   ============================================================ */

#include <Arduino.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <freertos/semphr.h>

#ifndef LCD_W
#define LCD_W 480
#endif
#ifndef LCD_H
#define LCD_H 480
#endif

#define CO_CS    1    // D0
#define CO_SCLK  7    // D8
#define CO_D0    8    // D9
#define CO_D1    9    // D10
#define CO_D2    2    // D1
#define CO_D3    3    // D2（strapping）
#define CO_RST   4    // D3

/* QSPI 的四条“opcode” */
#define CO_OP_CMD    0x02
#define CO_OP_PIXELS 0x32

static esp_lcd_panel_io_handle_t co5300_io = nullptr;
static SemaphoreHandle_t co5300_colorDone;
static uint8_t co5300_brightness = 255;

static bool co5300OnColorDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *ctx) {
  BaseType_t wake = pdFALSE;
  xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &wake);
  return wake == pdTRUE;
}

/* 一条 DCS 命令（32 bit 命令字 + 0..n 字节参数） */
static inline void co5300Cmd(uint8_t cmd, const uint8_t *param, size_t n) {
  if (!co5300_io) return;
  uint32_t word = (uint32_t(CO_OP_CMD) << 24) | (uint32_t(cmd) << 8);
  esp_lcd_panel_io_tx_param(co5300_io, word, param, n);
}

static inline void co5300Cmd1(uint8_t cmd, uint8_t value) { co5300Cmd(cmd, &value, 1); }

static inline void lcdSetWindow(int x0, int y0, int x1, int y1) {
  uint8_t col[4] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t row[4] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};
  co5300Cmd(0x2A, col, 4);   /* CASET */
  co5300Cmd(0x2B, row, 4);   /* RASET */
}

static inline void lcdPushPixels(const uint16_t *src, size_t count) {
  if (!co5300_io) return;
  uint32_t word = (uint32_t(CO_OP_PIXELS) << 24) | (uint32_t(0x2C) << 8);
  if (esp_lcd_panel_io_tx_color(co5300_io, word, src, count * 2) == ESP_OK)
    xSemaphoreTake(co5300_colorDone, portMAX_DELAY);
}

/* 0x51 亮度：AMOLED 没有背光，这是唯一的亮度旋钮 */
static inline void lcdSetBrightness(uint8_t level) {
  if (!co5300_io) return;
  co5300_brightness = level;
  co5300Cmd1(0x51, level);
}

static inline void lcdInit() {
  /* 复位：低 ≥10us，释放后 ≥120ms 才发初始化（见硬件文档 3.6 / 4.4） */
  pinMode(CO_RST, OUTPUT);
  digitalWrite(CO_RST, HIGH); delay(10);
  digitalWrite(CO_RST, LOW);  delay(20);
  digitalWrite(CO_RST, HIGH); delay(120);

  spi_bus_config_t bus = {};
  bus.sclk_io_num = CO_SCLK;
  bus.data0_io_num = CO_D0;
  bus.data1_io_num = CO_D1;
  bus.data2_io_num = CO_D2;
  bus.data3_io_num = CO_D3;
  bus.max_transfer_sz = LCD_W * 40 * 2;   /* 和 LVGL 的横带缓冲对齐 */
  bus.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_QUAD;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
    Serial.println("[lcd] QSPI 总线初始化失败");
    return;
  }

  esp_lcd_panel_io_spi_config_t io = {};
  io.cs_gpio_num = CO_CS;
  io.dc_gpio_num = -1;        /* QSPI 用命令字区分，不需要 DC */
  io.spi_mode = 0;
  io.pclk_hz = 40 * 1000 * 1000;
  io.trans_queue_depth = 2;
  io.lcd_cmd_bits = 32;
  io.lcd_param_bits = 8;
  io.flags.quad_mode = true;
  co5300_colorDone = xSemaphoreCreateBinary();
  if (!co5300_colorDone) {
    Serial.println("[lcd] QSPI 传输信号量分配失败");
    return;
  }
  io.on_color_trans_done = co5300OnColorDone;
  io.user_ctx = co5300_colorDone;
  if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &co5300_io) != ESP_OK) {
    vSemaphoreDelete(co5300_colorDone);
    Serial.println("[lcd] 面板 IO 创建失败");
    return;
  }

  co5300Cmd(0x11, nullptr, 0);  /* Sleep out */
  delay(120);

  /* ---- 下面这段必须换成模组厂给的初始化表 ----
     顺序参考 CO5300 数据手册的 DCS 命令集：
       0x53 写 BCTRL 使能亮度控制 → 0x51 亮度 → 0x3A 像素格式 → 0x29 开显示 */
  co5300Cmd1(0x53, 0x20);        /* BCTRL：写 0x24/0x20 才能用 0x51 调亮度 */
  co5300Cmd1(0x51, co5300_brightness);
  co5300Cmd1(0x3A, 0x55);        /* RGB565 */
  co5300Cmd1(0x36, 0x00);        /* MADCTL：方向/颜色顺序，装反了改这里 */
  co5300Cmd(0x29, nullptr, 0);  /* Display on */
  delay(20);
}

#endif /* RADAR01_LCD_CO5300_H */
