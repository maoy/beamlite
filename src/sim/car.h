// Soft-body vehicles: nodes, beams, wheels, skin and the vehicle definitions.
#pragma once
#include "sim/vec.h"
#include "sim/limits.h"

typedef struct { V3 p, v, f; float m; } Node;

enum { BEAM_NORMAL, BEAM_JOINT, BEAM_CABLE, BEAM_STOP };

typedef struct {
    int a, b;
    float rest, rest0;          // current (plastic) and original rest length
    float k, c, yield;          // stiffness, damping, plastic yield strain
    float brk;                  // JOINT/CABLE: elastic strain at which it snaps
    float stress;               // last elastic strain / yield (for display; |x|>1 means yielding)
    unsigned char type, broken;
} Beam;

typedef struct {
    int mount, upper;           // nodes the strut attaches to
    int front;
    float off;                  // lateral offset of the contact patch from the mount node
    float driveShare;           // fraction of engine force on this wheel
    int contact;
    float compress, load, slip, spin, steerAngle;
    V3 hub, cp, side;           // wheel centre, contact point, lateral axis
} Wheel;

enum { SURF_BODY, SURF_GLASS, SURF_UNDER, SURF_TONNEAU, SURF_TRIM, SURF_CHROME };

typedef struct {
    int v[3];
    unsigned char kind;         // SURF_*
    unsigned char edges;        // bit e: outline edge v[e] -> v[(e+1)%3]
    signed char panel;          // glass panel id, -1 if not glass
    float e0[3];                // original edge lengths (glass breakage)
} Tri;

typedef struct { float throttle, brake, steer; int handbrake; } Controls;

enum { TG_LATCHED, TG_OPEN, TG_HANGING, TG_GONE, TG_NONE };

// ---- vehicle definitions
// A body is nr (<= NR_MAX) cross-section rings from nose to tail. Each ring has floor-centre, floor-edge,
// sill, beltline and roof-edge nodes on each side; the table below shapes them.
typedef struct {
    float x, floorY, rkY, belt, top, tw;    // station x; heights (0 = floor underside); roof-edge half-width
    float ws;                               // width scale for sill/beltline here (1 = full width)
    unsigned char arch, bulk, seam;         // over a wheel arch; full bulkhead; door shut line
    signed char topPanel, sidePanel;        // for the gap to the next ring: -1 body, -2 tonneau, >=0 glass id
                                            // (side: left id, right = left + 1)
} Station;

typedef struct { int q[4]; float t, u0, u1, out; unsigned char rear; } LightStrip;

enum { VEH_PICKUP, VEH_HATCH, VEH_SEMI, VEH_POLICE, VEH_FUELTRUCK, VEH_AMBULANCE, VEH_COUNT };

typedef struct {
    const char *name, *blurb;
    int nr;
    Station st[NR_MAX];
    float floorHalf, sillHalf, beltHalf;    // half-widths
    int axleF, axleR, doorR0, doorR1, dashRing, bRing;
    int axleR2;                             // second rear axle ring (tandem), or -1
    float wheelWR, trackHalfR;              // rear wheel width (duals) and half-track; 0 = same as the front
    int noEdges, chromeNose;                // no panel outlines; the nose face is a chrome grille
    float mass;
    float batW, batX0, batX1, engW, engX0, engX1;   // extra mass (weight units) on floor nodes in [x0, x1]
    float crumpleF, crumpleR, cabinX0, cabinX1;     // structural zones (x)
    float kScale, yScale;                           // structure stiffness / yield multipliers
    float wheelR, wheelW, trackHalf;
    float suspRest, suspTravel, ks, cs, kbump;
    float brakeMax, engineF, enginePower, reverseF, driveFront;
    float rearSteer, maxLock, cdA;
    float spawnH;                           // drop-in floor height
    float tankSecs;                         // a full tank (or battery) lasts this long at full throttle
    int electric;                           // charges rather than fills up
    V3 seat;                                // driver's eye point (car-local; left-hand drive, so z < 0)
    float dashX, dashY;                     // dashboard top: x of its leading edge, height
    float rearSeatX;                        // rear bench cushion centre (x)
    int npanels, hasTailgate, lightStyle;   // lightStyle: 0 full-width bars, 1 corner lamps, 2 drawn by the renderer
    int smooth;                             // smooth-shaded paint without panel outlines
    int wheelStyle;                         // 0 flat aero covers, 1 dark multi-spoke alloys
    int mirrorRing, spoilerRing;            // ring for door mirrors / roof spoiler (-1 = none)
    V3 paint;
    float tyreGrip;                         // tyre grip multiplier (1 stock; the customize menu's tyres)
    int glassTint;                          // 0 stock, 1 light, 2 dark (drawn)
} VehicleDef;

typedef struct {
    const VehicleDef *def; int type;
    Node n[MAX_NODES]; int nn, nBody;   // nodes [0, nBody) are the body; the rest is the tailgate
    Beam b[MAX_BEAMS]; int nb;
    Tri t[MAX_TRIS]; int nt;
    Wheel w[MAX_WHEELS]; int nw;        // FL, FR, RL, RR (, second rear axle L, R)
    V3 rest[MAX_NODES];                 // node positions in the car-local frame when built (paint coordinates)
    Controls ctl;
    float steer;                // actual front-wheel angle (rad)
    V3 pos, vel, fwd, right, up, bmin, bmax;
    V3 comLocal;                // body centre of mass in car-local coordinates (at build)
    V3 color;
    float damage;               // 0..100
    int brokenBeams;
    int exploded;
    int split, splitPending;    // torn in two against a tree or pole (see car_split); about to be
    float splitX;               // where it struck, car-local x
    int siren;                  // police: lights and siren running
    float fuel;                 // what is left in the tank (or battery), 0..1
    int active;
    // Glass: each panel shatters as a whole when its frame is strained.
    int npanels, glassBrokenCount;
    unsigned char glassBroken[MAX_PANELS];
    unsigned glassNew;          // bitmask of panels that shattered since the renderer last looked
    // Tailgate: hinged at the bottom, latched at the top, check straps hold it level when open.
    int tgLatch[6], tgHingeL[3], tgHingeR[3], tgStrap[2];
    int tailgate;               // TG_*
    int tgNode[4];              // tailgate corners: top L, top R, bottom L, bottom R
    LightStrip lights[4]; int nlights;
    int mirrorNode[4];          // belt nodes L, R at the mirror ring and the ring behind it (-1 = none)
    int spoilerNode[4];         // roof-edge nodes L, R at the spoiler ring and the ring ahead of it
    int aPillar[2][8], naPillar;  // roof-edge nodes along each windshield side (L, R), base to top
    int bPillar[4];             // belt and roof-edge nodes at the B-pillar: L belt, L roof, R belt, R roof
    float grip;                 // road-surface grip multiplier (1 dry, ~0.85 wet, ~0.5 snow)
} Car;
