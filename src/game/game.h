// Everything the frame loop keeps from one frame to the next, and what it works out for this one.
#pragma once
#include "app.h"

typedef struct Game {
    World world;
    int nextSlot;                           // the car slot the next spawned truck takes once all are full
    // the camera
    Camera3D cam;
    float camHeading, camYawOff, camPitch, camDist, idleOrbit;
    Vector3 camPos;
    int camMode;
    // switches
    int beamView, paused, slowmo, help, fancy;
    float acc;                              // physics time not yet simulated
    // this frame
    float dt;
    Airframe *air, *hel, *ap;               // the airliner, the helicopter, and the one being flown
    float vF;                               // the player's car's forward speed
    Controls ctl;                           // what is sent to the player's car
    V3 playerAt;                            // where the player is, however they are getting about
    int steps;                              // physics substeps run
} Game;
