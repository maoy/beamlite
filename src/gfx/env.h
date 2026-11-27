// Surroundings: lighting preset, the baked sun and ambient light, the weather and lying snow.
#pragma once
#include "app.h"

extern V3 SUN, AMB, SUNC;   // baked lighting: sun direction, ambient and sun multipliers
extern const Env ENVS[2];
extern int envIdx;
extern const Env *ENV;
void set_env(int i);
extern float snowCover;
Color snow_over(Color c, float k);
float smoothk(float e0, float e1, float x);
Color lit(Color c, V3 n, float k);

enum { WEATHER_DRY, WEATHER_WET, WEATHER_RAIN, WEATHER_SNOW, WEATHER_COUNT };
extern int weather;   // WEATHER_* (scripted runs start wet, as they always have)
extern const char *WEATHER_NAME[WEATHER_COUNT];
float weather_wet(void);
float weather_rain(void);
float weather_grip(void);
