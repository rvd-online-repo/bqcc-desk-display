#ifndef STRIP_UI_H
#define STRIP_UI_H

#include "model.h"

#define SCREEN_W 1600
#define SCREEN_H 600

int  ui_init(const config_t *c);      /* builds the screen; returns -1 if fonts are missing */
void ui_set_time(time_t now);
void ui_set_weather(const weather_t *w);
void ui_set_calendar(const calendar_t *cal, time_t now);

#endif
