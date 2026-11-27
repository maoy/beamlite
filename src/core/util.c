// Small maths and conversion helpers used everywhere.
#include "core/util.h"

Vector3 RV(V3 a) { return (Vector3){a.x, a.y, a.z}; }


float frand(void) { return (float)GetRandomValue(0, 10000) / 10000.0f; }

float wrap_pi(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
