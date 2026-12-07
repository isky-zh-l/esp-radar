#ifndef RADAR01_INPUT_H
#define RADAR01_INPUT_H
/* ============================================================
   input.h —— 输入抽象层
   ------------------------------------------------------------
   上层（app.h）只认事件，不关心事件从哪来：

       EV_SWIPE_LEFT   左滑 / 'l' ','   → 下一页
       EV_SWIPE_RIGHT  右滑 / 'r' '.'   → 上一页
       EV_UP           上移 / 'k' '8'   → 列表选中上一条
       EV_DOWN         下移 / 'j' '2'   → 列表选中下一条
       EV_CONFIRM      确认 / 回车 'e'  → 进详情
       EV_BACK         返回 / 'b' ESC   → 退出详情

   串口命令用于仿真与调试，CST9220 坐标直接交给 LVGL。
   ============================================================ */

#include <Arduino.h>
#include "config.h"

#if RADAR_TOUCH
#include <Wire.h>
#include "lvgl.h"

static bool (*inputContactHandler)(const lv_point_t *, unsigned);
static uint8_t touchAddr = TOUCH_ADDRESS;   /* 实测地址，inputBegin 里定 */

/* CST9220 report format as used by Waveshare's CST9217/CST9220 BSP. */
static inline void touchRead(lv_indev_t *indev, lv_indev_data_t *data) {
  static lv_point_t points[2];
  static unsigned count;
  static uint32_t lastValid;
  uint32_t now = millis();
  uint8_t report[15];
  Wire.beginTransmission(touchAddr);
  Wire.write(0xD0);
  Wire.write(0x00);
  if (Wire.endTransmission(false) == 0 &&
      Wire.requestFrom(touchAddr, (uint8_t)sizeof(report)) == sizeof(report)) {
    for (uint8_t &byte : report) byte = (uint8_t)Wire.read();
    if (report[6] == 0xAB) {
      lastValid = now;
      count = 0;
      unsigned reported = report[5] & 0x7F;
      lv_display_t *display = lv_indev_get_display(indev);
      for (unsigned i = 0; i < reported && i < 2; ++i) {
        const uint8_t *p = report + (i == 0 ? 0 : 7);
        if ((p[0] & 0x0F) != 0x06) continue;
        int x = (p[1] << 4) | (p[3] >> 4);
        int y = (p[2] << 4) | (p[3] & 0x0F);
        if (TOUCH_SWAP_XY) { int oldX = x; x = y; y = oldX; }
        x = constrain(x, 0, 479);
        y = constrain(y, 0, 479);
        if (TOUCH_INVERT_X) x = 479 - x;
        if (TOUCH_INVERT_Y) y = 479 - y;
        points[count++] = {x * (lv_display_get_horizontal_resolution(display) - 1) / 479,
                           y * (lv_display_get_vertical_resolution(display) - 1) / 479};
      }
    }
  }
  if (now - lastValid > 100) count = 0;
  if (inputContactHandler && inputContactHandler(points, count)) lv_indev_wait_release(indev);
  data->point = points[0];
  data->state = count ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
#endif

enum InputEvent : uint8_t {
  EV_NONE = 0,
  EV_SWIPE_LEFT,
  EV_SWIPE_RIGHT,
  EV_UP,
  EV_DOWN,
  EV_CONFIRM,
  EV_BACK,
  EV_RECENT
};

static inline void inputBegin() {
#if RADAR_TOUCH
  if (!Wire.begin(TOUCH_SDA, TOUCH_SCL, 100000)) return;
  Wire.setTimeOut(12);

  /* CST9220 的 7 位地址各版本不一致（0x5A / 0x15 都见过），两个都试一次。
     探测只是发一个空事务看有没有 ACK，不会改动芯片状态。 */
  auto probe = [](uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
  };
  if (!probe(TOUCH_ADDRESS)) {
    if (probe(TOUCH_ADDRESS_ALT)) {
      touchAddr = TOUCH_ADDRESS_ALT;
      Serial.printf("[touch] CST9220 at 0x%02X\n", touchAddr);
    } else {
      Serial.println("[touch] CST9220 not detected");
      return;
    }
  } else {
    Serial.printf("[touch] CST9220 at 0x%02X\n", touchAddr);
  }
  lv_indev_t *touch = lv_indev_create();
  if (!touch) return;
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, touchRead);
  lv_indev_set_display(touch, lv_display_get_default());
#endif
}

/* ---------- 串口命令 ---------- */
static inline InputEvent inputPollSerial() {
  while (Serial.available()) {
    int c = Serial.read();
    switch (c) {
      case 'l': case 'L': case ',': return EV_SWIPE_LEFT;
      case 'r': case 'R': case '.': return EV_SWIPE_RIGHT;
      case 'k': case 'K': case '8': return EV_UP;
      case 'j': case 'J': case '2': return EV_DOWN;
      case 'e': case 'E': case '\r': return EV_CONFIRM;
      case 'b': case 'B': case 0x1b: return EV_BACK;
      case 'h': case 'H': return EV_RECENT;
      case '\n': break;          /* 回车会发 \r\n，\n 忽略掉 */
      default: break;
    }
  }
  return EV_NONE;
}

static inline InputEvent inputPoll() {
  return inputPollSerial();
}

#endif /* RADAR01_INPUT_H */
