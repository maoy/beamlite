// The vehicles: shape and tuning.
#include "sim/vehicle_defs.h"

static VehicleDef DEFS[VEH_COUNT];
static int defsReady;

// ---- Stainless pickup: 5.68 m long, 2.02 m wide, 1.79 m tall at the roof apex, 3.81 m wheelbase.
// The signature profile: one straight line from the nose up to the roof apex, another down to the tail.
#define PU_ARCH 0.54f
static float pu_top(float x) {
    if (x >= 0.05f) return lerpf(1.32f, 0.58f, (x - 0.05f) / (2.84f - 0.05f));
    return lerpf(1.32f, 0.78f, (0.05f - x) / (0.05f + 2.84f));
}
static float pu_tw(float x) {
    if (x >= 1.28f) return 0.95f;
    if (x >= 0.05f) return lerpf(0.74f, 0.95f, (x - 0.05f) / (1.28f - 0.05f));
    if (x >= -0.95f) return lerpf(0.74f, 0.80f, (0.05f - x) / 1.0f);
    if (x >= -1.60f) return lerpf(0.80f, 0.97f, (-0.95f - x) / 0.65f);
    return 0.97f;
}

static void define_pickup(VehicleDef *d) {
    static const float X[18] = {2.84f, 2.62f, 2.40f, 2.22f, 1.84f, 1.46f, 1.28f, 0.85f, 0.40f, 0.05f, -0.45f, -0.95f, -1.38f, -1.60f, -1.97f, -2.34f, -2.56f, -2.84f};
    static const float FY[18] = {0.14f, 0.06f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.10f};
    static const float RK[18] = {0.24f, 0.16f, 0.14f, PU_ARCH, PU_ARCH, PU_ARCH, 0.14f, 0.14f, 0.14f, 0.14f, 0.14f, 0.14f, 0.14f, PU_ARCH, PU_ARCH, PU_ARCH, 0.14f, 0.20f};
    static const unsigned char BULK[18] = {1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1};
    d->nr = 18;
    for (int r = 0; r < 18; r++) {
        Station *s = &d->st[r];
        float x = X[r], top = pu_top(x);
        *s = (Station){x, FY[r], RK[r], fminf(0.70f, top - 0.08f), top, pu_tw(x), 1.0f, RK[r] > 0.3f, BULK[r], 0, -1, -1};
        s->seam = (r == 7 || r == 10 || r == 11);
        if (r == 6) s->topPanel = 0;                                    // long windshield runs down the hood line
        if (r == 7 || r == 8) { s->topPanel = 0; s->sidePanel = 3; }   // windshield, front side glass
        else if (r == 9) { s->topPanel = 1; s->sidePanel = 5; }        // glass roof, rear side glass
        else if (r == 10) s->topPanel = 2;                              // rear glass
        else if (r >= 11) s->topPanel = -2;                             // tonneau over the bed
    }
    d->name = "STAINLESS PICKUP";
    d->blurb = "3.1 t  |  dual-motor AWD  |  rear steer";
    d->floorHalf = 0.62f; d->sillHalf = 0.97f; d->beltHalf = 1.01f;
    d->axleF = 4; d->axleR = 14; d->doorR0 = 7; d->doorR1 = 10; d->dashRing = 7; d->bRing = 10;
    d->mass = 3100.0f;
    d->batW = 3.0f; d->batX0 = -1.00f; d->batX1 = 1.30f;      // structural battery pack
    d->engW = 0.0f; d->engX0 = d->engX1 = 0;
    d->crumpleF = 2.05f; d->crumpleR = -2.40f; d->cabinX0 = -1.00f; d->cabinX1 = 0.95f;
    d->kScale = 1.0f; d->yScale = 1.0f;
    d->wheelR = 0.44f; d->wheelW = 0.30f; d->trackHalf = 0.86f;
    d->suspRest = 0.12f; d->suspTravel = 0.24f; d->ks = 70000.0f; d->cs = 6500.0f; d->kbump = 600000.0f;
    d->brakeMax = 8000.0f; d->engineF = 20000.0f; d->enginePower = 440000.0f; d->reverseF = 9000.0f; d->driveFront = 0.45f;
    d->rearSteer = 0.30f; d->maxLock = 0.58f; d->cdA = 0.62f;
    d->spawnH = CAR_SPAWN_H;
    d->seat = v3(-0.35f, 1.12f, -0.42f); d->dashX = 1.05f; d->dashY = 0.88f; d->rearSeatX = -0.72f;
    d->npanels = 7; d->hasTailgate = 1; d->lightStyle = 0;
    d->smooth = 0; d->wheelStyle = 0; d->mirrorRing = -1; d->spoilerRing = -1;
    d->tankSecs = 420.0f; d->electric = 1;                    // a big battery
    d->paint = v3(0.71f, 0.72f, 0.74f);
}

// ---- Sparrow: a modern compact five-door hatchback, proportioned after a current C-segment
// hatch. 4.37 m long, 1.79 m wide, 1.45 m tall, 2.64 m wheelbase, ~1.35 t, 2.0 L front-wheel drive.
// Long sloping hood into a steeply raked windshield; the roof peaks over the front seats and
// falls away to a spoiler over a raked hatch; the window line kicks up into a pointed rear
// quarter window; round wheel arches and flared rear haunches. Heights are above the floor
// underside, which sits ~0.15 m off the ground.
static void define_hatch(VehicleDef *d) {
    // x, floor, sill, belt, top, roof-edge half-width, width scale, arch, bulkhead, seam, top glass, side glass
    static const Station S[] = {
        { 2.185f, 0.25f, 0.30f, 0.42f, 0.50f, 0.58f, 0.80f, 0, 1, 0, -1, -1},   //  0 nose (front fascia)
        { 2.080f, 0.14f, 0.18f, 0.50f, 0.58f, 0.66f, 0.90f, 0, 0, 0, -1, -1},   //  1 hood leading edge
        { 1.900f, 0.05f, 0.10f, 0.56f, 0.64f, 0.70f, 0.96f, 0, 0, 0, -1, -1},   //  2
        { 1.685f, 0.00f, 0.10f, 0.62f, 0.68f, 0.72f, 1.00f, 0, 0, 0, -1, -1},   //  3 front arch, lower front
        { 1.545f, 0.00f, 0.48f, 0.65f, 0.71f, 0.72f, 1.00f, 1, 0, 0, -1, -1},   //  4
        { 1.285f, 0.00f, 0.58f, 0.70f, 0.75f, 0.72f, 1.00f, 1, 1, 0, -1, -1},   //  5 front axle
        { 1.025f, 0.00f, 0.48f, 0.74f, 0.79f, 0.72f, 1.00f, 1, 0, 0, -1, -1},   //  6
        { 0.885f, 0.00f, 0.10f, 0.77f, 0.81f, 0.71f, 1.00f, 0, 0, 0, -1, -1},   //  7 front arch, lower rear
        { 0.750f, 0.00f, 0.08f, 0.80f, 0.84f, 0.70f, 1.00f, 0, 1, 1,  0,  2},   //  8 cowl / A-pillar base / dash
        { 0.400f, 0.00f, 0.08f, 0.82f, 1.05f, 0.64f, 1.00f, 0, 0, 0,  0,  2},   //  9
        { 0.050f, 0.00f, 0.08f, 0.84f, 1.22f, 0.60f, 1.00f, 0, 0, 0,  0,  2},   // 10 windshield top
        {-0.200f, 0.00f, 0.08f, 0.86f, 1.29f, 0.59f, 1.00f, 0, 0, 0, -1,  2},   // 11 roof header
        {-0.550f, 0.00f, 0.08f, 0.88f, 1.30f, 0.58f, 1.00f, 0, 1, 1, -1,  4},   // 12 B-pillar (roof peak)
        {-0.955f, 0.00f, 0.10f, 0.91f, 1.28f, 0.58f, 1.02f, 0, 0, 1, -1,  6},   // 13 rear door shut / arch lower front
        {-1.095f, 0.00f, 0.48f, 0.95f, 1.26f, 0.57f, 1.03f, 1, 0, 0, -1,  6},   // 14
        {-1.355f, 0.00f, 0.58f, 1.00f, 1.23f, 0.56f, 1.04f, 1, 1, 0, -1, -1},   // 15 rear axle; C-pillar behind
        {-1.615f, 0.00f, 0.48f, 1.04f, 1.21f, 0.55f, 1.03f, 1, 0, 0,  1, -1},   // 16 roof end / spoiler root
        {-1.755f, 0.00f, 0.10f, 0.92f, 1.06f, 0.58f, 0.99f, 0, 0, 0,  1, -1},   // 17 rear arch lower rear; hatch glass
        {-1.950f, 0.03f, 0.12f, 0.80f, 0.88f, 0.62f, 0.94f, 0, 0, 0, -1, -1},   // 18 hatch glass bottom
        {-2.120f, 0.15f, 0.22f, 0.70f, 0.80f, 0.64f, 0.88f, 0, 0, 0, -1, -1},   // 19 lower hatch
        {-2.185f, 0.26f, 0.32f, 0.60f, 0.72f, 0.62f, 0.82f, 0, 1, 0, -1, -1},   // 20 tail (rear fascia)
    };
    d->nr = (int)(sizeof S / sizeof S[0]);
    for (int r = 0; r < d->nr; r++) d->st[r] = S[r];
    d->name = "SPARROW HATCHBACK";
    d->blurb = "1.35 t  |  2.0 L front-wheel drive  |  sport hatch";
    d->floorHalf = 0.58f; d->sillHalf = 0.84f; d->beltHalf = 0.86f;
    d->axleF = 5; d->axleR = 15; d->doorR0 = 8; d->doorR1 = 12; d->dashRing = 8; d->bRing = 12;
    d->mass = 1350.0f;
    d->batW = 0.8f; d->batX0 = -1.30f; d->batX1 = -0.60f;     // fuel tank under the rear seat
    d->engW = 2.0f; d->engX0 = 0.80f; d->engX1 = 2.10f;       // transverse engine and gearbox up front
    d->crumpleF = 1.75f; d->crumpleR = -1.85f; d->cabinX0 = -0.96f; d->cabinX1 = 0.76f;
    d->kScale = 0.42f; d->yScale = 0.85f;
    d->wheelR = 0.32f; d->wheelW = 0.225f; d->trackHalf = 0.77f;      // 225/40 R18
    d->suspRest = -0.06f; d->suspTravel = 0.16f; d->ks = 30000.0f; d->cs = 2400.0f; d->kbump = 300000.0f;
    d->brakeMax = 3900.0f; d->engineF = 6800.0f; d->enginePower = 95000.0f; d->reverseF = 3500.0f; d->driveFront = 1.0f;
    d->rearSteer = 0.0f; d->maxLock = 0.62f; d->cdA = 0.41f;
    d->spawnH = 0.22f;
    d->seat = v3(-0.52f, 1.00f, -0.38f); d->dashX = 0.52f; d->dashY = 0.80f; d->rearSeatX = -1.12f;
    d->npanels = 8; d->hasTailgate = 0; d->lightStyle = 1;
    d->smooth = 1; d->wheelStyle = 1; d->mirrorRing = 8; d->spoilerRing = 16;
    d->tankSecs = 300.0f;
    d->paint = v3(0.93f, 0.33f, 0.09f);                       // bright orange
}

// ---- Long-nose semi: a classic conventional tractor with a sleeper, bobtail. 8.25 m long, 2.45 m
// over the fenders, 3.0 m tall, 8.2 t, three axles (tandem drive, dual tyres). The body rings are the
// narrow butterfly hood, the cab and sleeper box, and the bare frame behind; bumper, fenders, stacks,
// tanks and the rest of the brightwork are drawn by the renderer on these nodes.
static void define_semi(VehicleDef *d) {
    static const Station S[] = {
        { 3.80f, 0.12f, 0.50f, 1.26f, 1.40f, 0.50f, 0.52f, 0, 1, 0, -1, -1},   //  0 grille
        { 3.60f, 0.04f, 0.46f, 1.28f, 1.43f, 0.50f, 0.52f, 0, 0, 0, -1, -1},   //  1
        { 3.25f, 0.00f, 0.45f, 1.30f, 1.45f, 0.50f, 0.52f, 0, 0, 0, -1, -1},   //  2
        { 2.95f, 0.00f, 0.45f, 1.31f, 1.47f, 0.50f, 0.52f, 0, 1, 0, -1, -1},   //  3 front axle
        { 2.55f, 0.00f, 0.45f, 1.32f, 1.49f, 0.50f, 0.53f, 0, 0, 0, -1, -1},   //  4
        { 2.10f, 0.00f, 0.45f, 1.33f, 1.51f, 0.51f, 0.54f, 0, 0, 0, -1, -1},   //  5
        { 1.70f, 0.00f, 0.45f, 1.34f, 1.53f, 0.52f, 0.56f, 0, 1, 0, -1, -1},   //  6 hood rear / cowl
        { 1.55f, 0.00f, 0.35f, 1.50f, 1.58f, 0.98f, 0.875f, 0, 1, 1,  0, -1},  //  7 firewall, dash, windshield base
        { 1.36f, 0.00f, 0.35f, 1.50f, 2.42f, 0.93f, 0.875f, 0, 0, 1, -1,  1},  //  8 windshield top / door front
        { 0.80f, 0.00f, 0.35f, 1.50f, 2.46f, 0.93f, 0.875f, 0, 0, 0, -1,  1},  //  9
        { 0.30f, 0.00f, 0.35f, 1.50f, 2.46f, 0.93f, 0.875f, 0, 1, 1, -1, -1},  // 10 cab rear / sleeper front
        {-0.60f, 0.00f, 0.35f, 1.50f, 2.46f, 0.93f, 0.875f, 0, 0, 0, -1, -1},  // 11 sleeper
        {-1.45f, 0.00f, 0.35f, 1.50f, 2.46f, 0.93f, 0.875f, 0, 1, 1, -1, -1},  // 12 sleeper rear
        {-1.56f, 0.00f, 0.20f, 0.40f, 0.46f, 0.45f, 0.40f, 0, 0, 0, -2, -1},   // 13 frame deck
        {-2.00f, 0.00f, 0.20f, 0.40f, 0.46f, 0.45f, 0.40f, 0, 0, 0, -2, -1},   // 14
        {-2.40f, 0.00f, 0.20f, 0.40f, 0.46f, 0.45f, 0.40f, 0, 0, 0, -2, -1},   // 15
        {-2.75f, 0.00f, 0.20f, 0.40f, 0.46f, 0.45f, 0.40f, 0, 1, 0, -2, -1},   // 16 first drive axle
        {-3.40f, 0.00f, 0.20f, 0.40f, 0.46f, 0.45f, 0.40f, 0, 0, 0, -2, -1},   // 17
        {-4.05f, 0.00f, 0.20f, 0.40f, 0.46f, 0.45f, 0.40f, 0, 1, 0, -2, -1},   // 18 second drive axle
        {-4.45f, 0.00f, 0.20f, 0.40f, 0.46f, 0.45f, 0.40f, 0, 1, 0, -1, -1},   // 19 frame end
    };
    d->nr = (int)(sizeof S / sizeof S[0]);
    for (int r = 0; r < d->nr; r++) d->st[r] = S[r];
    d->name = "LONG-NOSE SEMI";
    d->blurb = "8.2 t  |  600 hp tandem drive  |  flame livery";
    d->floorHalf = 0.55f; d->sillHalf = 1.20f; d->beltHalf = 1.20f;
    d->axleF = 3; d->axleR = 16; d->axleR2 = 18; d->doorR0 = 8; d->doorR1 = 10; d->dashRing = 7; d->bRing = 10;
    d->mass = 8200.0f;
    d->batW = 1.5f; d->batX0 = -1.40f; d->batX1 = 0.40f;      // fuel tanks under the cab
    d->engW = 3.0f; d->engX0 = 1.60f; d->engX1 = 3.40f;       // 15 L diesel and gearbox under the hood
    d->crumpleF = 3.10f; d->crumpleR = -4.20f; d->cabinX0 = -1.45f; d->cabinX1 = 1.56f;
    d->kScale = 2.4f; d->yScale = 1.0f;
    d->wheelR = 0.52f; d->wheelW = 0.30f; d->trackHalf = 1.02f; d->wheelWR = 0.62f; d->trackHalfR = 0.91f;
    d->suspRest = 0.05f; d->suspTravel = 0.20f; d->ks = 230000.0f; d->cs = 15000.0f; d->kbump = 1600000.0f;
    d->brakeMax = 9400.0f; d->engineF = 27000.0f; d->enginePower = 450000.0f; d->reverseF = 12000.0f; d->driveFront = 0.0f;
    d->rearSteer = 0.0f; d->maxLock = 0.66f; d->cdA = 3.6f;
    d->spawnH = 0.56f;
    d->seat = v3(0.72f, 2.02f, -0.52f); d->dashX = 1.36f; d->dashY = 1.60f; d->rearSeatX = -0.75f;
    d->npanels = 3; d->hasTailgate = 0; d->lightStyle = 2;
    d->smooth = 0; d->wheelStyle = 2; d->mirrorRing = -1; d->spoilerRing = -1;
    d->noEdges = 1; d->chromeNose = 1;
    d->tankSecs = 480.0f;                                     // two saddle tanks
    d->paint = v3(0.05f, 0.09f, 0.42f);                       // deep blue under the flames
}

// ---- Police interceptor: a full-size five-door SUV in black and white. 5.04 m long, 1.96 m wide,
// 1.78 m tall, 3.03 m wheelbase, 2.25 t, 400 hp through all four wheels. Upright nose and tailgate,
// a long flat roof (the light bar sits on it; the renderer draws that and the push bar), and a
// third side window behind the rear doors. Heights are above the floor underside, ~0.22 m up.
// ---- Airfield fuel truck: a cab-over rigid tanker. 7.4 m long, 2.45 m wide, 3.45 m tall, 4.6 m
// wheelbase, 13 t loaded, dual tyres at the back. A flat-fronted cab with a raked screen, then the
// tank: its rings make a rounded octagon, so it is part of the body (it dents and it collides). The
// renderer paints the cab red and adds the bumper, beacon, ladder, hose reels and stripes. Stopped
// beside the airliner or the helicopter, it refuels them (E).
static void define_fueltruck(VehicleDef *d) {
    // x, floor, sill, belt, top, roof-edge half-width, width scale, arch, bulkhead, seam, top glass, side glass
    static const Station S[] = {
        { 3.20f, 0.10f, 0.45f, 1.40f, 1.62f, 0.95f, 0.96f, 0, 1, 0, -1, -1},   //  0 front: bumper line, grille
        { 3.14f, 0.02f, 0.40f, 1.50f, 1.72f, 0.97f, 1.00f, 0, 0, 0,  0, -1},   //  1 windscreen base
        { 2.92f, 0.00f, 0.40f, 1.55f, 2.62f, 0.98f, 1.00f, 0, 0, 1, -1,  1},   //  2 windscreen top, door front
        { 2.50f, 0.00f, 0.40f, 1.56f, 2.66f, 0.98f, 1.00f, 0, 1, 0, -1,  1},   //  3 front axle
        { 2.00f, 0.00f, 0.40f, 1.56f, 2.66f, 0.98f, 1.00f, 0, 0, 1, -1, -1},   //  4 door rear
        { 1.50f, 0.00f, 0.40f, 1.56f, 2.66f, 0.98f, 1.00f, 0, 1, 0, -1, -1},   //  5 cab rear
        { 1.32f, 0.00f, 0.30f, 0.50f, 0.56f, 0.45f, 0.40f, 0, 0, 0, -2, -1},   //  6 the frame between cab and tank
        { 1.12f, 0.00f, 0.62f, 1.70f, 2.40f, 0.72f, 0.96f, 0, 1, 0, -1, -1},   //  7 tank front head
        { 0.30f, 0.00f, 0.62f, 1.75f, 2.45f, 0.74f, 0.98f, 0, 0, 0, -1, -1},   //  8
        {-0.80f, 0.00f, 0.62f, 1.75f, 2.45f, 0.74f, 0.98f, 0, 1, 0, -1, -1},   //  9 baffle
        {-1.90f, 0.00f, 0.62f, 1.75f, 2.45f, 0.74f, 0.98f, 0, 0, 0, -1, -1},   // 10
        {-2.10f, 0.00f, 0.62f, 1.75f, 2.45f, 0.74f, 0.98f, 0, 1, 0, -1, -1},   // 11 rear axle
        {-3.30f, 0.00f, 0.62f, 1.75f, 2.45f, 0.74f, 0.98f, 0, 0, 0, -1, -1},   // 12
        {-4.10f, 0.10f, 0.62f, 1.70f, 2.40f, 0.72f, 0.96f, 0, 1, 0, -1, -1},   // 13 tank rear head
        {-4.22f, 0.12f, 0.40f, 0.60f, 0.70f, 0.70f, 0.90f, 0, 1, 0, -1, -1},   // 14 rear cabinet (hose reels)
    };
    d->nr = (int)(sizeof S / sizeof S[0]);
    for (int r = 0; r < d->nr; r++) d->st[r] = S[r];
    d->name = "AIRFIELD FUEL TRUCK";
    d->blurb = "13 t  |  18,000 L of jet fuel  |  refuels aircraft: E";
    d->floorHalf = 0.55f; d->sillHalf = 1.20f; d->beltHalf = 1.20f;
    d->axleF = 3; d->axleR = 11; d->doorR0 = 2; d->doorR1 = 4; d->dashRing = 1; d->bRing = 4;
    d->wheelWR = 0.62f; d->trackHalfR = 0.91f;
    d->mass = 13000.0f;
    d->batW = 4.0f; d->batX0 = -4.0f; d->batX1 = 1.1f;       // the load: jet fuel along the tank
    d->engW = 2.0f; d->engX0 = 1.6f; d->engX1 = 3.0f;        // diesel under the cab
    d->crumpleF = 2.90f; d->crumpleR = -3.90f; d->cabinX0 = 1.50f; d->cabinX1 = 2.95f;
    d->kScale = 2.4f; d->yScale = 1.0f;
    d->wheelR = 0.52f; d->wheelW = 0.30f; d->trackHalf = 1.02f;
    d->suspRest = 0.05f; d->suspTravel = 0.20f; d->ks = 260000.0f; d->cs = 17000.0f; d->kbump = 1800000.0f;
    d->brakeMax = 11000.0f; d->engineF = 30000.0f; d->enginePower = 240000.0f; d->reverseF = 13000.0f; d->driveFront = 0.0f;
    d->rearSteer = 0.0f; d->maxLock = 0.62f; d->cdA = 4.2f;
    d->spawnH = 0.56f;
    d->seat = v3(2.45f, 2.05f, -0.52f); d->dashX = 2.95f; d->dashY = 1.62f; d->rearSeatX = 1.8f;
    d->npanels = 3; d->hasTailgate = 0; d->lightStyle = 1;
    d->smooth = 0; d->wheelStyle = 2; d->mirrorRing = -1; d->spoilerRing = -1;
    d->noEdges = 1;
    d->tankSecs = 540.0f;
    d->paint = v3(0.90f, 0.90f, 0.88f);                       // white tank (the cab is painted red)
}

static void define_police(VehicleDef *d) {
    // x, floor, sill, belt, top, roof-edge half-width, width scale, arch, bulkhead, seam, top glass, side glass
    static const Station S[] = {
        { 2.520f, 0.28f, 0.34f, 0.58f, 0.70f, 0.70f, 0.84f, 0, 1, 0, -1, -1},   //  0 nose
        { 2.420f, 0.16f, 0.20f, 0.66f, 0.78f, 0.76f, 0.92f, 0, 0, 0, -1, -1},   //  1 hood leading edge
        { 2.220f, 0.05f, 0.10f, 0.72f, 0.83f, 0.80f, 0.97f, 0, 0, 0, -1, -1},   //  2
        { 2.040f, 0.00f, 0.10f, 0.76f, 0.86f, 0.82f, 1.00f, 0, 0, 0, -1, -1},   //  3 front arch, lower front
        { 1.880f, 0.00f, 0.56f, 0.78f, 0.88f, 0.82f, 1.00f, 1, 0, 0, -1, -1},   //  4
        { 1.580f, 0.00f, 0.68f, 0.81f, 0.91f, 0.82f, 1.00f, 1, 1, 0, -1, -1},   //  5 front axle
        { 1.280f, 0.00f, 0.56f, 0.84f, 0.93f, 0.82f, 1.00f, 1, 0, 0, -1, -1},   //  6
        { 1.120f, 0.00f, 0.10f, 0.86f, 0.95f, 0.81f, 1.00f, 0, 0, 0, -1, -1},   //  7 front arch, lower rear
        { 0.950f, 0.00f, 0.08f, 0.88f, 0.97f, 0.80f, 1.00f, 0, 1, 1,  0,  2},   //  8 cowl / A-pillar base / dash
        { 0.620f, 0.00f, 0.08f, 0.90f, 1.24f, 0.75f, 1.00f, 0, 0, 0,  0,  2},   //  9
        { 0.300f, 0.00f, 0.08f, 0.92f, 1.47f, 0.72f, 1.00f, 0, 0, 0,  0,  2},   // 10 windshield top
        { 0.050f, 0.00f, 0.08f, 0.93f, 1.54f, 0.72f, 1.00f, 0, 0, 0, -1,  2},   // 11 roof header
        {-0.350f, 0.00f, 0.08f, 0.94f, 1.56f, 0.72f, 1.00f, 0, 1, 1, -1,  4},   // 12 B-pillar
        {-0.990f, 0.00f, 0.10f, 0.96f, 1.56f, 0.72f, 1.00f, 0, 0, 1, -1,  6},   // 13 rear door shut / arch lower front
        {-1.150f, 0.00f, 0.56f, 0.97f, 1.55f, 0.72f, 1.00f, 1, 0, 0, -1,  6},   // 14
        {-1.450f, 0.00f, 0.68f, 0.98f, 1.54f, 0.71f, 1.00f, 1, 1, 0, -1,  6},   // 15 rear axle
        {-1.750f, 0.00f, 0.56f, 0.99f, 1.52f, 0.71f, 1.00f, 1, 0, 0, -1,  6},   // 16
        {-1.910f, 0.00f, 0.10f, 1.00f, 1.50f, 0.70f, 0.99f, 0, 0, 0,  1, -1},   // 17 rear arch lower rear; roof end, D-pillar
        {-2.290f, 0.03f, 0.12f, 0.98f, 1.06f, 0.76f, 0.97f, 0, 0, 0, -1, -1},   // 18 tailgate glass bottom
        {-2.450f, 0.15f, 0.22f, 0.80f, 0.90f, 0.76f, 0.92f, 0, 0, 0, -1, -1},   // 19 lower tailgate
        {-2.520f, 0.28f, 0.34f, 0.62f, 0.74f, 0.72f, 0.86f, 0, 1, 0, -1, -1},   // 20 tail
    };
    d->nr = (int)(sizeof S / sizeof S[0]);
    for (int r = 0; r < d->nr; r++) d->st[r] = S[r];
    d->name = "POLICE INTERCEPTOR";
    d->blurb = "2.25 t  |  400 hp AWD  |  siren: I";
    d->floorHalf = 0.66f; d->sillHalf = 0.95f; d->beltHalf = 0.98f;
    d->axleF = 5; d->axleR = 15; d->doorR0 = 8; d->doorR1 = 12; d->dashRing = 8; d->bRing = 12;
    d->mass = 2250.0f;
    d->batW = 1.0f; d->batX0 = -1.40f; d->batX1 = -0.60f;     // fuel tank under the rear seat
    d->engW = 2.4f; d->engX0 = 0.95f; d->engX1 = 2.35f;       // twin-turbo V6, gearbox and transfer case
    d->crumpleF = 2.05f; d->crumpleR = -2.15f; d->cabinX0 = -1.00f; d->cabinX1 = 0.96f;
    d->kScale = 0.70f; d->yScale = 0.92f;
    d->wheelR = 0.38f; d->wheelW = 0.255f; d->trackHalf = 0.84f;      // 255/60 R18
    d->suspRest = -0.06f; d->suspTravel = 0.20f; d->ks = 52000.0f; d->cs = 4200.0f; d->kbump = 450000.0f;
    d->brakeMax = 6500.0f; d->engineF = 13000.0f; d->enginePower = 298000.0f; d->reverseF = 5500.0f; d->driveFront = 0.40f;
    d->rearSteer = 0.0f; d->maxLock = 0.60f; d->cdA = 0.85f;
    d->spawnH = 0.30f;
    d->seat = v3(-0.25f, 1.22f, -0.42f); d->dashX = 0.72f; d->dashY = 0.96f; d->rearSeatX = -1.05f;
    d->npanels = 8; d->hasTailgate = 0; d->lightStyle = 1;
    d->smooth = 1; d->wheelStyle = 1; d->mirrorRing = 8; d->spoilerRing = -1;
    d->tankSecs = 330.0f;
    d->paint = v3(0.05f, 0.05f, 0.06f);                       // black; the renderer paints the doors and roof white
}

// ---- Ambulance: a box-body van. A short hood and a steep windshield, the cab roof rising into a
// tall square patient box with a big side window, a light bar on the box's front edge. 6.0 m long,
// 2.1 m wide, 2.7 m tall, 3.9 m wheelbase, rear-wheel drive.
static void define_ambulance(VehicleDef *d) {
    // x, floor, sill, belt, top, roof-edge half-width, width scale, arch, bulkhead, seam, top glass, side glass
    static const Station S[] = {
        { 3.000f, 0.30f, 0.36f, 0.78f, 0.90f, 0.82f, 0.90f, 0, 1, 0, -1, -1},   //  0 nose: grille and headlamps
        { 2.920f, 0.16f, 0.20f, 0.86f, 0.98f, 0.88f, 0.97f, 0, 0, 0, -1, -1},   //  1 hood leading edge
        { 2.700f, 0.05f, 0.10f, 0.92f, 1.04f, 0.92f, 1.00f, 0, 0, 0, -1, -1},   //  2
        { 2.500f, 0.00f, 0.10f, 0.95f, 1.08f, 0.93f, 1.00f, 0, 0, 0, -1, -1},   //  3 front arch, lower front
        { 2.320f, 0.00f, 0.56f, 0.97f, 1.10f, 0.93f, 1.00f, 1, 0, 0, -1, -1},   //  4
        { 2.000f, 0.00f, 0.72f, 0.99f, 1.13f, 0.93f, 1.00f, 1, 1, 0, -1, -1},   //  5 front axle
        { 1.680f, 0.00f, 0.56f, 1.01f, 1.16f, 0.93f, 1.00f, 1, 0, 0, -1, -1},   //  6
        { 1.500f, 0.00f, 0.10f, 1.02f, 1.18f, 0.93f, 1.00f, 0, 0, 0, -1, -1},   //  7 front arch, lower rear
        { 1.300f, 0.00f, 0.08f, 1.04f, 1.20f, 0.92f, 1.00f, 0, 1, 1,  0,  2},   //  8 cowl / A-pillar base / dash
        { 1.020f, 0.00f, 0.08f, 1.05f, 1.62f, 0.90f, 1.00f, 0, 0, 0,  0,  2},   //  9
        { 0.740f, 0.00f, 0.08f, 1.06f, 2.02f, 0.89f, 1.00f, 0, 0, 0, -1,  2},   // 10 windshield top; cab roof
        { 0.300f, 0.00f, 0.08f, 1.07f, 2.32f, 0.96f, 1.00f, 0, 1, 1, -1, -1},   // 11 cab door shut; the box's front face
        { 0.100f, 0.00f, 0.08f, 1.07f, 2.36f, 0.98f, 1.00f, 0, 0, 0, -1,  4},   // 12 box side window
        {-1.300f, 0.00f, 0.10f, 1.07f, 2.36f, 0.98f, 1.00f, 0, 0, 1, -1, -1},   // 13 window rear; rear arch, lower front
        {-1.550f, 0.00f, 0.56f, 1.07f, 2.36f, 0.98f, 1.00f, 1, 0, 0, -1, -1},   // 14
        {-1.900f, 0.00f, 0.72f, 1.07f, 2.36f, 0.98f, 1.00f, 1, 1, 0, -1, -1},   // 15 rear axle
        {-2.250f, 0.00f, 0.56f, 1.07f, 2.36f, 0.98f, 1.00f, 1, 0, 0, -1, -1},   // 16
        {-2.450f, 0.00f, 0.10f, 1.07f, 2.36f, 0.98f, 1.00f, 0, 0, 0, -1, -1},   // 17 rear arch, lower rear
        {-2.950f, 0.03f, 0.12f, 1.06f, 2.34f, 0.98f, 0.99f, 0, 0, 1, -1, -1},   // 18 rear doors
        {-3.020f, 0.25f, 0.30f, 1.02f, 2.30f, 0.96f, 0.97f, 0, 1, 0, -1, -1},   // 19 tail
    };
    d->nr = (int)(sizeof S / sizeof S[0]);
    for (int r = 0; r < d->nr; r++) d->st[r] = S[r];
    d->name = "AMBULANCE";
    d->blurb = "3.6 t  |  6.0 L V8, rear drive  |  siren: I";
    d->floorHalf = 0.70f; d->sillHalf = 1.00f; d->beltHalf = 1.04f;
    d->axleF = 5; d->axleR = 15; d->doorR0 = 8; d->doorR1 = 11; d->dashRing = 8; d->bRing = 11;
    d->mass = 3600.0f;
    d->batW = 1.0f; d->batX0 = -1.20f; d->batX1 = -0.40f;     // fuel tank under the box floor
    d->engW = 2.6f; d->engX0 = 1.40f; d->engX1 = 2.85f;       // V8 under the short hood
    d->crumpleF = 2.60f; d->crumpleR = -2.70f; d->cabinX0 = 0.30f; d->cabinX1 = 1.30f;
    d->kScale = 0.95f; d->yScale = 1.0f;
    d->wheelR = 0.40f; d->wheelW = 0.245f; d->trackHalf = 0.88f;      // 245/75 R16
    d->suspRest = 0.0f; d->suspTravel = 0.22f; d->ks = 80000.0f; d->cs = 6500.0f; d->kbump = 650000.0f;
    d->brakeMax = 8500.0f; d->engineF = 16000.0f; d->enginePower = 220000.0f; d->reverseF = 7500.0f; d->driveFront = 0.0f;
    d->rearSteer = 0.0f; d->maxLock = 0.60f; d->cdA = 1.35f;
    d->spawnH = 0.32f;
    d->seat = v3(0.72f, 1.48f, -0.48f); d->dashX = 1.26f; d->dashY = 1.12f; d->rearSeatX = -0.60f;
    d->npanels = 6; d->hasTailgate = 0; d->lightStyle = 1;
    d->smooth = 1; d->wheelStyle = 1; d->mirrorRing = 8; d->spoilerRing = -1;
    d->tankSecs = 420.0f;
    d->paint = v3(0.93f, 0.94f, 0.96f);                       // white; the renderer adds the red skirt
}

const VehicleDef *vehicle_def(int type) {
    if (!defsReady) {
        define_pickup(&DEFS[VEH_PICKUP]); define_hatch(&DEFS[VEH_HATCH]); define_semi(&DEFS[VEH_SEMI]); define_police(&DEFS[VEH_POLICE]);
        define_fueltruck(&DEFS[VEH_FUELTRUCK]); define_ambulance(&DEFS[VEH_AMBULANCE]);
        DEFS[VEH_PICKUP].axleR2 = DEFS[VEH_HATCH].axleR2 = DEFS[VEH_POLICE].axleR2 = DEFS[VEH_FUELTRUCK].axleR2 = DEFS[VEH_AMBULANCE].axleR2 = -1;
        for (int i = 0; i < VEH_COUNT; i++) DEFS[i].tyreGrip = 1.0f;
        defsReady = 1;
    }
    return &DEFS[type < 0 || type >= VEH_COUNT ? 0 : type];
}
