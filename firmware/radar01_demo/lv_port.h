#ifndef RADAR01_LV_PORT_H
#define RADAR01_LV_PORT_H
/* ============================================================
   lv_port.h —— LVGL 与面板驱动之间的桥
   ------------------------------------------------------------
   lcd.h 那层完全不动，这里只做两件事：
     1. 给 LVGL 一块绘制缓冲（真机放 PSRAM）
     2. flush 时把这块横带交给 lcdPushPixels()（大端/ QSPI 细节在 lcd_*.h）
   ============================================================ */

#include "lcd.h"
#include "lvgl.h"

static lv_display_t *lv_disp = nullptr;
static lv_color_t   *lv_draw_buf = nullptr;

/* 行数越少内存越省，刷得越勤。480 宽 × 40 行 × 2B ≈ 38 KB */
#define LV_BUF_LINES 40

static void lvFlushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *px) {
  int w = lv_area_get_width(area);
  int h = lv_area_get_height(area);
  uint16_t *src = (uint16_t *)px;

#if LCD_PANEL_CO5300
  lv_draw_sw_rgb565_swap(src, (uint32_t)w * h);
#endif
  lcdSetWindow(area->x1, area->y1, area->x1 + w - 1, area->y1 + h - 1);
  lcdPushPixels(src, (size_t)w * h);   /* 面板相关的细节都在 lcd_*.h 里 */
  lv_display_flush_ready(disp);
}

static void lvPortInit() {
  if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) < LV_MEM_SIZE) {
    Serial.println("[lv] insufficient PSRAM for UI pool");
    abort();
  }
  lv_init();

  lv_disp = lv_display_create(LCD_W, LCD_H);
  lv_display_set_flush_cb(lv_disp, lvFlushCb);

  size_t bytes = (size_t)LCD_W * LV_BUF_LINES * 2;

#if defined(ESP32)
  lv_draw_buf = (lv_color_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  if (!lv_draw_buf) lv_draw_buf = (lv_color_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
#endif
  if (!lv_draw_buf) lv_draw_buf = (lv_color_t *)malloc(bytes);
  if (!lv_draw_buf) {
    Serial.println("[lv] 缓冲分配失败");
    return;
  }

  lv_display_set_buffers(lv_disp, lv_draw_buf, NULL, bytes,
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
}

#endif /* RADAR01_LV_PORT_H */
