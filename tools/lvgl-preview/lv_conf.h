/**
 * lv_conf.h —— PC 预览用的最小 LVGL 9 配置
 * 只改必要的几项，其余用 lv_conf_internal.h 的默认值。
 * （不要乱关控件：LVGL 内部有依赖检查，比如 spinbox 需要 textarea）
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16
#define LV_USE_TJPGD 1

/* 内存池：PC 上给足 */
#define LV_MEM_SIZE (256 * 1024)

/* 字体：内置 montserrat 几档，够画标题/正文/小字 */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_36 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 0
#define LV_USE_ASSERT_MALLOC 0

#endif /* LV_CONF_H */
