// Small maths and conversion helpers used everywhere.
#pragma once
#include "app.h"

Vector3 RV(V3 a);
float lerpf(float a, float b, float t);
float clampf(float v, float a, float b);
float frand(void);
float wrap_pi(float a);
