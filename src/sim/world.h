// What the world holds: boxes, buildings, trees, regions, aircraft and ducks.
#pragma once
#include "sim/car.h"

typedef struct { V3 mn, mx; int bld; int dead; short stn, part; } Box;   // bld: the building it belongs to, -1 (plain concrete) or BOX_DRESSED; dead: knocked down
                                                                       // stn: 1 + the filling station it is part of (0: none), part: which part (STN_*)
#define BOX_DRESSED -2      // a box drawn as part of something else (a filling station's pumps and pillars)

// Buildings collide as their box; the rest of this is for the renderer.
// wedge: the screen-clad tower in the bowtie; steps: the red grandstand; concourse: a glass pier of gates
// running along z; rotunda: a round terminal (drawn round, collides as its box)
enum { BLD_HOUSE, BLD_SHOP, BLD_APARTMENT, BLD_TOWER, BLD_WAREHOUSE, BLD_WEDGE, BLD_STEPS, BLD_TERMINAL, BLD_ATC, BLD_HANGAR, BLD_CONCOURSE, BLD_ROTUNDA, BLD_KIOSK };   // kiosk: a filling station's shop
typedef struct {
    V3 mn, mx;                  // walls (mn.y is below ground on slopes)
    float ground;               // street level at the building
    float roof;                 // gable height above the walls (houses, warehouses)
    int kind, front;            // front face: 0 +x, 1 -x, 2 +z, 3 -z
    unsigned seed;
    int box;                    // its collision box
    // Destruction (see sim/step.c): hard hits add up to permanent damage; past `strength` it collapses.
    float strength, damage;     // N s of impact
    float hitImp;               // impact gathered for the next breach event, and where it landed
    V3 hitP, hitN;              // impulse-weighted sums of contact point and wall normal
    float hitQuiet;             // time since the last contact that added to hitImp
    int collapsed;              // 1 once it has gone
    float collapseT;            // 0..1 through the collapse (the rubble mound rises with it)
    float moundH;               // height of the rubble pile it leaves
    V3 fallDir;                 // horizontal direction it leans as it goes (away from what hit it)
} Building;

// Something the renderer should show: a wall breached at p (outward normal n) by `imp` N s of impact,
// or (collapse = 1) building `bld` starting to come down.
typedef struct { int bld; V3 p, n; float imp; int collapse; } BldEvent;
#define MAX_BLD_EVENTS 64

// Filling stations can be wrecked (see sim/blast.c). Each has nine solid parts: four pumps, four canopy
// pillars and the price sign's post. A hard enough knock smashes a part off its base; a hard hit on a
// pump blows the whole station up.
enum { STN_PUMP0 = 0, STN_PILLAR0 = 4, STN_SIGN = 8, STN_PARTS = 9 };
#define MAX_STATIONS 8
typedef struct {
    float partHit[STN_PARTS];   // how hard each part was hit in the crash under way: closing speed (m/s), mass-weighted
    float quiet;                // time since the last contact
    int touched;                // a crash is under way
    int byPlayer;               // the player's car was in on the crash under way
    unsigned gone;              // parts smashed off (bit per part)
    unsigned goneNew;           // ... since the renderer last took them
    int blown, blastNew;        // blown up; and the renderer and game have not yet seen it
    int blownByPlayer;
    V3 blastP;                  // where it went off
} FuelStop;

// Trees collide as a vertical trunk cylinder. Thin ones snap and fall when hit hard enough.
enum { TREE_CONIFER, TREE_BROADLEAF, TREE_POLE };     // a pole is a street lamp: a thin steel post that shears off
typedef struct {
    float x, y, z;              // trunk base
    float r, h;                 // trunk radius, overall height
    float breakImp;             // impulse (N s) that snaps it; 0 = unbreakable
    float imp;                  // recent impulse (decays)
    float tilt, tiltVel;        // fall angle (rad) once broken
    V3 fall;                    // horizontal fall direction
    unsigned char kind, broken;
} Tree;

// ---- the world
// One world made of regions laid side by side along a highway that runs east-west (along x, at z = 0)
// through all of them, with the sea along the north. Each region is one of the original maps, built in
// its own local frame (origin on the highway) and placed at (ox, oz): the airport and its bay in the
// west, the town with the proving ground in the middle, New York, and LaGuardia by the water in the east.
enum { MAP_DEFAULT, MAP_NEWYORK, MAP_AIRPORT, MAP_LGA, MAP_COUNT };
const char *map_name(int map);
typedef struct RegionDef RegionDef;      // see maps/region_def.h
typedef struct {
    int map;                    // MAP_*: what is built there
    float ox, oz;               // where its local origin sits in the world
    float x0, x1, z0, z1;       // its extent, local
    const char *name;
    const RegionDef *def;
} Region;
#define NREGIONS 4
enum { REG_AIRPORT, REG_TOWN, REG_NEWYORK, REG_LGA };
extern const int REGION_ORDER[NREGIONS];   // the order regions are built and dressed in
const Region *region_get(int r);
int region_at(float x, float z);        // the region whose extent holds (x, z), or -1 (the country between)
int region_of_map(int map);
#define HWY_X0 -2300.0f                 // the highway, end to end
#define HWY_X1 3000.0f

// A parked aircraft: an airliner (nose position and the unit direction from nose to tail) or a
// helicopter (mast position on the pad, and the direction from nose to tail).
enum { AC_AIRLINER, AC_HELI };
typedef struct { float x, z, dx, dz; unsigned seed; int kind; } Plane;
#define MAX_PLANES 16

// Its soft-body airframe (~40 t of nodes and beams on its landing gear; see sim/airliner.c).
#define AF_RINGS 17             // fuselage frames
#define AF_RN 10                // nodes per frame (k = 0 on the right side, counter-clockwise seen from the nose)
#define AF_EN 6                 // nodes per engine ring
typedef struct {
    Car c;                      // nodes, beams, skin triangles (no def, no wheels)
    unsigned char paint[MAX_TRIS];  // per triangle: 0 white, 1 belly, 2 livery, 3 glass, 4 wing, 5 nacelle, 6 dark
    int ring[AF_RINGS][AF_RN];
    int wing[2][4][4];          // [right, left][span station][LE top, LE bottom, TE top, TE bottom]
    int eng[2][2][AF_EN];       // [side][intake ring, exhaust ring][k]
    int gear[3][2];             // nose, right main, left main: wheel node, strut top node
    int gearWheel[3][2];        // the two wheel nodes of each leg
    int noseNode, tailNode, nFusTris;
    unsigned seed;
    int asleep;                 // not simulated until a car comes near
    float quiet, vmax;
    // ---- flight (see sim/airliner.c): lifting surfaces, engines, wheels, and the pilot's controls
    struct { int n[4], m[4]; float a0, slope, gain, flap; unsigned char ctl; signed char flip; } surf[12];   // LE in, LE out, TE out, TE in (m: the same corners on the other skin)
    int nsurf;
    int pilot;                  // flown by the player: never sleeps, controls below apply
    float thr, pitch, roll, yaw, flaps, brake;   // inputs: throttle 0..1, stick/pedals -1..1, flaps 0..1, wheel brakes 0..1
    float elev, ail, rud, trim; // control deflections after rate limits and speed scaling; pitch trim
    V3 pos, vel, fwd, up, right;    // centre of mass and body axes
    float airspeed, aoa, agl;   // m/s, wing angle of attack (rad), height of the wheels above the ground
    int onGround, stall;
    int wrecked;                // too broken to fly: engines and controls are dead, the wings no longer lift
    float fuel;                 // what is left in the tanks, 0..1: the engines burn it, and stop when it is gone
    int nbroken;                // snapped beams (updated as it breaks up)
    // ---- helicopter (kind AC_HELI; see sim/heli.c). thr is the collective lever, pitch/roll the cyclic, yaw the pedals.
    int kind;                   // AC_*
    int mast[2], hub[4];        // mast base and rotor head; four nodes around the head that carry the rotor thrust
    int trHub, skid[2][5];      // tail-rotor hub; skids [right, left] from the upturned tip back
    int stabTip[2], finTop;     // stabiliser tips [right, left] and the top of the fin (navigation lights)
    float rpm;                  // main rotor speed, 0..1 of nominal (the engine spools it up and down)
    float rotorAngle, trAngle;  // blade angles, for drawing
    float lift;                 // rotor thrust / weight, last substep
    int rotorBroken, tailBroken;    // blades struck something: no lift / no anti-torque
    float strikeT;              // seconds since a rotor strike (for the renderer's debris), -1 never
    // ---- going up (sim/blast.c): a hard hit while it is doing over AC_BLOW_SPEED sets the fuel off
    float fastT;                // > 0 for half a second after it was last over AC_BLOW_SPEED
    V3 velLag;                  // its velocity, trailing a tenth of a second behind
    float hitSpeed;             // fastest head-on closing speed of its nose against a car or another aircraft since the last check
    int blown, blastNew;        // blew up; blastNew until the renderer has made the fireball
    V3 blastP;                  // where
    // ---- breaking up (sim/blast.c): over AC_VNE for too long, or a hard hit on the ground
    float overT;                // seconds over AC_VNE
    float lagT;                 // seconds velLag has been trailing (since it was built)
    int brokenUp;               // came apart into pieces
    // ---- the customize menu's tuning (1 = stock; set to 1 when built) and its look (drawn)
    float thrustK, brakeK, tankK, authK, yawK;  // engine thrust / rotor power, wheel brakes, tank size, stick authority, tail rotor
    struct { int set, scheme, noWinglets; V3 body, accent; } look;   // set: use these colours instead of the stock paint
} Airframe;
int airframe_damaged_beams(const Airframe *A);
void airframe_update_frame(Airframe *A);

// Rubber ducks hidden around the map: behind buildings, under trees, out in the fields, on low roofs
// (knock the building down, or land on it), afloat in the bay. Get your vehicle up to one and press Y.
#define MAX_DUCKS 40
typedef struct {
    V3 p;                       // where it sits (on a roof: the roof top; afloat: the sea surface)
    float yaw;
    int bld;                    // the building whose roof it is on, or -1
    int water;                  // afloat: bobs on the waves
    int found;
} Duck;

// A street post: a lamp (its arm reaching toward dx, dz) or a traffic signal. Its trunk is in tree[].
#define MAX_POLES 1400
#define MAX_SIGNALS 256
typedef struct { float x, z, dx, dz; int tree, signal; } PoleSpot;     // signal: the traffic signal's index, -1 for a lamp

typedef struct {
    Car cars[MAX_CARS]; int ncars;
    Box box[MAX_BOXES]; int nbox;
    Building bld[MAX_BLD]; int nbld;
    Tree tree[MAX_TREES]; int ntree;
    int treesDown;
    PoleSpot pole[MAX_POLES]; int npole;     // world_add_street_poles fills these
    int bldDown;                // buildings knocked down
    BldEvent bev[MAX_BLD_EVENTS]; int nbev;   // breaches and collapses since the renderer last took them
    Plane planes[MAX_PLANES]; int nplanes;
    Airframe air[MAX_PLANES];   // one per plane
    int flyable;                // the airliner on the runway the player can fly, or -1
    int heli;                   // the helicopter on the helipad, or -1
    Duck duck[MAX_DUCKS]; int nduck;
    FuelStop stn[MAX_STATIONS];  // the filling stations' state (maps/stations.c places them)
    // Uniform grid (CSR) of static obstacles: item < MAX_BOXES is a box, otherwise a tree.
    int gridStart[GRID_NX * GRID_NZ + 1];
    int gridItem[MAX_GRID_ITEMS];
} World;
