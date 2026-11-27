// Which weather it is, and how wet and slippery that makes things.
#include "gfx/weather.h"

// O cycles dry / wet / rain. Wet roads reflect (render.c) and cost ~12-20% tyre grip;
// rain adds falling streaks and ripples; any wet road throws spray off the tyres.

int weather = 0;                         // 0 dry, 1 wet, 2 rain, 3 snow (scripted runs start wet, as they always have)
const char *WEATHER_NAME[] = {"DRY", "WET", "RAIN", "SNOW"};
float weather_wet(void) { return weather == 1 ? 0.75f : (weather == 2 ? 1.0f : 0.0f); }
float weather_rain(void) { return weather == 2 ? 1.0f : 0.0f; }
float weather_grip(void) { return weather == 3 ? 0.5f : (weather == 2 ? 0.8f : (weather == 1 ? 0.85f : 1.0f)); }
