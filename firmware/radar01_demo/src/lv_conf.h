/**
 * lv_conf.h —— ESP32 固件的 LVGL 9 配置
 * 只改必要的几项，其余用 lv_conf_internal.h 的默认值。
 * （不要乱关控件：LVGL 内部有依赖检查，比如 spinbox 需要 textarea）
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16
#define LV_USE_TJPGD 1

/* 六页界面超过原来的 48 KiB；使用已启用的 OPI PSRAM，保留内部 RAM 给 DMA/Wi-Fi。 */
#define LV_MEM_SIZE (512 * 1024)
#define LV_MEM_POOL_INCLUDE "esp_heap_caps.h"
#define LV_MEM_POOL_ALLOC(bytes) heap_caps_malloc((bytes), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

/* 字体：内置 montserrat 几档，够画标题/正文/小字 */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_36 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_ASSERT_HANDLER_INCLUDE <stdlib.h>
#define LV_ASSERT_HANDLER abort();

#endif /* LV_CONF_H */
