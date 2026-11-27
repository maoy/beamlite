// Which weather it is, and how wet and slippery that makes things.
#pragma once
#include "app.h"

#define WEATHER_COUNT 4

extern int weather;   // 0 dry, 1 wet, 2 rain, 3 snow (scripted runs start wet, as they always have)
extern const char *WEATHER_NAME[4];
float weather_wet(void);
float weather_rain(void);
float weather_grip(void);
