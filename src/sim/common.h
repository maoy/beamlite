// What every file of the simulation includes: the public interface, helpers and tuning constants.
#pragma once
#include "sim/physics.h"
#include "sim/mathx.h"
#include <string.h>
#include <stdlib.h>

#define GRAV 9.81f
#define MU_TIRE 1.15f
#define LAT_STIFF 3.0f            // lateral force per unit load per m/s of slip
#define MU_GROUND 0.55f           // body scraping on the ground
#define NODE_R 0.28f              // node collision radius (car vs car)
#define KC 600000.0f
#define CC 5000.0f
#define GLASS_STRAIN 0.03f        // frame distortion that shatters a glass panel
#define BLD_STRENGTH_K 420.0f     // N s of impact per m^2 of (volume^2/3): the one knob for how tough buildings are
#define BLD_HIT_SPEED 2.5f        // m/s into a wall before a contact counts as damage (resting contact does not)
