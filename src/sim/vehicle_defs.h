// The four vehicles: shape and tuning.
#pragma once
#include "sim/common.h"

//
// Local frame: +x forward, +y up (0 = underside of the floor), +z right.

#define NP 9                      // nodes per ring, in perimeter order:
enum { P_C, P_FL, P_RKL, P_BLL, P_TPL, P_TPR, P_BLR, P_RKR, P_FR };
