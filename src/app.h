// What every file of the game (not the headless simulation or the synthesiser) includes.
#pragma once

#include "raylib.h"
#include "rlgl.h"
#include "raymath.h"
#include "sim/physics.h"
#include "gfx/render.h"
#include "sim/traffic.h"
#include "audio/audio.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#ifdef __APPLE__
#include <OpenGL/gl3.h>
#endif
