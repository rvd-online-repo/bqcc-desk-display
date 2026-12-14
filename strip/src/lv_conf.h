/* Minimal LVGL 9.2 config for the desk strip. Anything not set here uses
 * LVGL's defaults (lv_conf_internal.h). */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 32

#define LV_USE_STDLIB_MALLOC  LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING  LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_USE_OS LV_OS_NONE

#define LV_USE_DRAW_SW 1
#define LV_DRAW_SW_COMPLEX 1

#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

/* We style everything ourselves. */
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0

/* TTF fonts (Inter + Material Icons) rendered at runtime, loaded from memory. */
#define LV_USE_TINY_TTF 1
#define LV_TINY_TTF_FILE_SUPPORT 0
#define LV_FONT_MONTSERRAT_14 1

#if defined(STRIP_SDL)
  #define LV_USE_SDL 1
  #define LV_SDL_INCLUDE_PATH <SDL2/SDL.h>
  #define LV_SDL_RENDER_MODE LV_DISPLAY_RENDER_MODE_DIRECT
  #define LV_SDL_BUF_COUNT 1
#endif

#if defined(STRIP_FBDEV)
  #define LV_USE_LINUX_FBDEV 1
  #define LV_USE_EVDEV 1
#endif

#endif /* LV_CONF_H */
