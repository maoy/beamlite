// Builds a vehicle's nodes, beams, skin and wheels from its definition.
#include "sim/car_build.h"
#include "sim/vehicle_defs.h"

static int is_floor(int p) { return p == P_C || p == P_FL || p == P_FR; }
static int is_door(int p) { return p == P_RKL || p == P_BLL || p == P_RKR || p == P_BLR; }

// Structural zones, by position along the body. kind: 0 shell, 1 floor/frame, 2 door skin.
static void material(const VehicleDef *d, float x, int kind, float *K, float *Y) {
    int crumple = x > d->crumpleF || x < d->crumpleR;
    int cabin = x < d->cabinX1 && x > d->cabinX0;
    // Yield force of a beam is ~0.7 * K * Y, independent of its length.
    if (kind == 2) { *K = 300000.0f; *Y = 0.020f; }                                            // door skins
    else if (kind) { *K = crumple ? 520000.0f : 900000.0f; *Y = crumple ? 0.030f : 0.050f; }   // frame / floor
    else if (crumple) { *K = 300000.0f; *Y = 0.025f; }                                          // crush zones, bumpers
    else if (cabin) { *K = 650000.0f; *Y = 0.045f; }                                            // safety cell
    else { *K = 420000.0f; *Y = 0.035f; }                                                       // fenders, bed sides
    *K *= d->kScale; *Y *= d->yScale;
}

// Builder scratch (single-threaded).
V3 L[MAX_NODES];
unsigned char ADJ[MAX_NODES][MAX_NODES];

int add_node(Car *c, V3 l, float m) {
    int i = c->nn++;
    L[i] = l;
    c->n[i].m = m;
    return i;
}

int add_beam(Car *c, int a, int b, float K, float yield, float brk, int type) {
    if (a == b || ADJ[a][b] || c->nb >= MAX_BEAMS) return -1;
    float len = vlen(vsub(L[a], L[b]));
    if (len < 1e-3f) return -1;
    ADJ[a][b] = ADJ[b][a] = 1;
    Beam *B = &c->b[c->nb];
    memset(B, 0, sizeof *B);
    B->a = a; B->b = b;
    B->rest = B->rest0 = len;
    // Axial stiffness ~ EA/L, then clamped so the explicit integrator stays stable
    // for the two masses it connects (short beams between light nodes would otherwise blow up).
    const float h = 1.0f / SIM_HZ;
    float ma = c->n[a].m, mb = c->n[b].m, mu = ma * mb / (ma + mb);
    B->k = fminf(K * (0.7f / len), 0.10f * mu / (h * h));
    B->c = fminf(B->k * 0.0028f, 0.15f * mu / h);
    B->yield = yield; B->brk = brk; B->type = (unsigned char)type;
    return c->nb++;
}

void add_tri(Car *c, int a, int b, int d, int kind, int panel, int edges, V3 ref) {
    if (c->nt >= MAX_TRIS) return;
    V3 pa = L[a], pb = L[b], pd = L[d];
    V3 n = vcross(vsub(pb, pa), vsub(pd, pa));
    V3 ctr = vscale(vadd(vadd(pa, pb), pd), 1.0f / 3.0f);
    if (vdot(n, vsub(ctr, ref)) < 0) {        // wind so the normal points away from ref
        int t = b; b = d; d = t;
        edges = (edges & 2) | ((edges & 1) << 2) | ((edges >> 2) & 1);
    }
    Tri *T = &c->t[c->nt++];
    T->v[0] = a; T->v[1] = b; T->v[2] = d;
    T->kind = (unsigned char)kind; T->panel = (signed char)panel; T->edges = (unsigned char)edges;
    for (int e = 0; e < 3; e++) T->e0[e] = vlen(vsub(L[T->v[e]], L[T->v[(e + 1) % 3]]));
}

// Quad a-b-c-d; edge bits: 1 ab, 2 bc, 4 cd, 8 da.
static void add_quad(Car *c, int a, int b, int cc, int d, int kind, int panel, int e4, V3 ref) {
    add_tri(c, a, b, cc, kind, panel, (e4 & 1) | (e4 & 2), ref);
    add_tri(c, a, cc, d, kind, panel, ((e4 >> 2) & 1) << 1 | ((e4 >> 3) & 1) << 2, ref);
}

static void add_light(Car *c, int q0, int q1, int q2, int q3, float t, float u0, float u1, float out, int rear) {
    if (c->nlights >= 4) return;
    c->lights[c->nlights++] = (LightStrip){{q0, q1, q2, q3}, t, u0, u1, out, (unsigned char)rear};
}

void car_build(Car *c, V3 pos, float yaw, V3 color) { car_build_vehicle(c, VEH_PICKUP, pos, yaw, color); }

void car_build_vehicle(Car *c, int type, V3 pos, float yaw, V3 color) { car_build_def(c, vehicle_def(type), type, pos, yaw, color); }

void car_build_def(Car *c, const VehicleDef *D, int type, V3 pos, float yaw, V3 color) {
    const Station *ST = D->st;
    const int nr = D->nr;
    memset(c, 0, sizeof *c);
    c->fuel = 1.0f;
    memset(ADJ, 0, sizeof ADJ);
    c->def = D; c->type = type;
    c->grip = 1.0f;
    c->color = color;
    c->active = 1;
    for (int i = 0; i < 6; i++) c->tgLatch[i] = -1;
    for (int i = 0; i < 3; i++) c->tgHingeL[i] = c->tgHingeR[i] = -1;
    c->tgStrap[0] = c->tgStrap[1] = -1;
    const float TG_MASS = D->hasTailgate ? 45.0f : 0.0f;

    // ---- nodes, with mass concentrated low: battery/tank and engine on the floor, drive units at the axles
    float wt[NR_MAX][NP], wsum = 0;
    for (int r = 0; r < nr; r++)
    for (int p = 0; p < NP; p++) {
        float w = is_floor(p) ? 1.6f : ((p == P_TPL || p == P_TPR) ? 1.0f : 1.2f);
        float x = ST[r].x;
        if (p == P_C && x < D->batX1 && x > D->batX0) w += D->batW;
        if (is_floor(p) && x < D->engX1 && x > D->engX0) w += D->engW;
        if ((p == P_FL || p == P_FR) && (r == D->axleF || r == D->axleR || r == D->axleR2)) w += 1.0f;
        wt[r][p] = w; wsum += w;
    }
    float unit = (D->mass - TG_MASS) / wsum;

    int R[NR_MAX][NP];
    for (int r = 0; r < nr; r++) {
        const Station *s = &ST[r];
        float x = s->x, fy = s->floorY, rk = s->rkY, sw = D->sillHalf * s->ws, bw = D->beltHalf * s->ws, fw = D->floorHalf;
        V3 l[NP] = {
            {x, fy, 0}, {x, fy, -fw}, {x, rk, -sw}, {x, s->belt, -bw}, {x, s->top, -s->tw},
            {x, s->top, s->tw}, {x, s->belt, bw}, {x, rk, sw}, {x, fy, fw},
        };
        for (int p = 0; p < NP; p++) R[r][p] = add_node(c, l[p], wt[r][p] * unit);
    }
    c->nBody = c->nn;
    {   // body centre of mass, for car_local_to_world()
        V3 m = v3(0, 0, 0); float M = 0;
        for (int i = 0; i < c->nBody; i++) { m = vadd(m, vscale(L[i], c->n[i].m)); M += c->n[i].m; }
        c->comLocal = vscale(m, 1.0f / M);
    }

    // ---- body structure
    for (int r = 0; r < nr; r++)                      // ring frames / bulkheads
    for (int a = 0; a < NP; a++)
    for (int b = a + 1; b < NP; b++) {
        int perim = (b - a == 1) || (a == 0 && b == NP - 1);
        float K, Y;
        material(D, ST[r].x, is_floor(a) && is_floor(b), &K, &Y);
        // Cross-bracing: full bulkheads at the ends, axles and cabin rear; the dash and B-pillar
        // rings are open across the cabin (people sit there), so their webs are lighter.
        if (!perim) K *= !ST[r].bulk ? 0.35f : (r == D->dashRing || r == D->bRing) ? 0.25f : 1.0f;
        add_beam(c, R[r][a], R[r][b], K, Y, 0, BEAM_NORMAL);
    }
    for (int r = 0; r + 1 < nr; r++) {                // shell between rings
        float xm = 0.5f * (ST[r].x + ST[r + 1].x);
        for (int p = 0; p < NP; p++) {
            int q = (p + 1) % NP;
            float K, Y;
            int cab = r >= D->doorR0 && r <= D->doorR1, door = cab && is_door(p) && is_door(q);
            material(D, xm, cab && is_door(p) ? 2 : is_floor(p), &K, &Y);
            add_beam(c, R[r][p], R[r + 1][p], K, Y, 0, BEAM_NORMAL);             // longitudinal
            material(D, xm, door ? 2 : is_floor(p) && is_floor(q), &K, &Y);
            add_beam(c, R[r][p], R[r + 1][q], 0.8f * K, Y, 0, BEAM_NORMAL);      // shear panel
            add_beam(c, R[r][q], R[r + 1][p], 0.8f * K, Y, 0, BEAM_NORMAL);
        }
    }
    const int rails[] = {P_C, P_FL, P_FR, P_BLL, P_BLR, P_TPL, P_TPR};   // frame rails, belt creases, roof rails
    for (int r = 0; r + 2 < nr; r++)
    for (int i = 0; i < 7; i++) {
        int p = rails[i];
        float K, Y;
        material(D, ST[r + 1].x, is_floor(p), &K, &Y);
        add_beam(c, R[r][p], R[r + 2][p], 0.6f * K, Y, 0, BEAM_NORMAL);
    }

    // ---- suspension towers: everything attached to a strut node is a stiffer, stronger subframe
    {
        static unsigned char strut[MAX_NODES];
        memset(strut, 0, sizeof strut);
        const int sp[4] = {P_FL, P_FR, P_RKL, P_RKR};
        for (int i = 0; i < 4; i++) {
            strut[R[D->axleF][sp[i]]] = 1; strut[R[D->axleR][sp[i]]] = 1;
            if (D->axleR2 >= 0) strut[R[D->axleR2][sp[i]]] = 1;
        }
        const float h = 1.0f / SIM_HZ;
        for (int i = 0; i < c->nb; i++) {
            Beam *B = &c->b[i];
            if (!strut[B->a] && !strut[B->b]) continue;
            float ma = c->n[B->a].m, mb = c->n[B->b].m, mu = ma * mb / (ma + mb);
            B->k = fminf(B->k * 1.5f, 0.10f * mu / (h * h));
            B->c = fminf(B->k * 0.0028f, 0.15f * mu / h);
            B->yield = fmaxf(B->yield, 0.07f);
        }
    }

    // ---- skin
    float xN = ST[0].x, xT = ST[nr - 1].x;
    for (int r = 0; r + 1 < nr; r++) {
        float xm = 0.5f * (ST[r].x + ST[r + 1].x);
        V3 ref = v3(clampf(xm, xT + 0.45f, xN - 0.45f), 0.40f, 0);
        for (int s = 0; s < NP; s++) {
            int p = s, q = (s + 1) % NP;
            int kind = SURF_BODY, panel = -1, e = 1 | 4;   // longitudinal edges are the creases
            if (s == 0 || s == 8) kind = SURF_UNDER;
            else if (s == 1 || s == 7) kind = SURF_TRIM;   // sill chamfer / wheel-well liner
            else if (s == 3 || s == 5) {                   // greenhouse side
                if (ST[r].sidePanel >= 0) panel = ST[r].sidePanel + (s == 5);
            } else if (s == 4) {                           // hood, windshield, roof, tonneau
                if (ST[r].topPanel >= 0) panel = ST[r].topPanel;
                else if (ST[r].topPanel == -2) kind = SURF_TONNEAU;
            }
            if (D->smooth || D->noEdges) e = 0;
            if (panel >= 0) { kind = SURF_GLASS; e = 15; }
            if (ST[r].seam && s >= 2 && s <= 6) e |= 8;
            add_quad(c, R[r][p], R[r + 1][p], R[r + 1][q], R[r][q], kind, panel, e, ref);
        }
    }
    c->npanels = D->npanels;
    {   // nose: front face, fan from the floor centre
        V3 ref = v3(xN - 0.8f, 0.4f, 0);
        for (int i = 1; i < NP - 1; i++) {
            int kind = (i == 1 || i == NP - 2) ? SURF_TRIM : D->chromeNose ? SURF_CHROME : SURF_BODY;
            int e = (D->smooth || D->noEdges) ? 0 : 2 | (i == 1 ? 1 : 0) | (i == NP - 2 ? 4 : 0);
            add_tri(c, R[0][P_C], R[0][i], R[0][i + 1], kind, -1, e, ref);
        }
    }
    int *T = R[nr - 1], *U = R[nr - 2];
    V3 tref = v3(xT + 0.8f, 0.4f, 0);
    if (D->hasTailgate) {   // tail: bumper below the tailgate opening, sail ends above it
        add_tri(c, T[P_C], T[P_FL], T[P_RKL], SURF_TRIM, -1, 3, tref);
        add_tri(c, T[P_C], T[P_RKL], T[P_RKR], SURF_TRIM, -1, 2, tref);
        add_tri(c, T[P_C], T[P_RKR], T[P_FR], SURF_TRIM, -1, 6, tref);
        add_tri(c, T[P_BLL], T[P_TPL], T[P_TPR], SURF_BODY, -1, 3, tref);
        add_tri(c, T[P_BLL], T[P_TPR], T[P_BLR], SURF_BODY, -1, 6, tref);
    } else {                // closed tail, like the nose
        for (int i = 1; i < NP - 1; i++) {
            int kind = (i == 1 || i == NP - 2) ? SURF_TRIM : SURF_BODY;
            int e = (D->smooth || D->noEdges) ? 0 : 2 | (i == 1 ? 1 : 0) | (i == NP - 2 ? 4 : 0);
            add_tri(c, T[P_C], T[i], T[i + 1], kind, -1, e, tref);
        }
    }

    // ---- tailgate (pickup): a separate rigid part (6 nodes, 15 beams)
    if (D->hasTailgate) {
        const float tx = xT - 0.02f, tz = 0.93f, m = TG_MASS / 6.0f;
        int BL = add_node(c, v3(tx, 0.24f, -tz), m), BR = add_node(c, v3(tx, 0.24f, tz), m);
        int TL = add_node(c, v3(tx - 0.06f, 0.66f, -tz), m), TR = add_node(c, v3(tx - 0.06f, 0.66f, tz), m);  // raked out
        int ML = add_node(c, v3(tx + 0.06f, 0.45f, -0.90f), m), MR = add_node(c, v3(tx + 0.06f, 0.45f, 0.90f), m);
        int tg[6] = {BL, BR, TL, TR, ML, MR};
        for (int i = 0; i < 6; i++)
            for (int j = i + 1; j < 6; j++) add_beam(c, tg[i], tg[j], 420000.0f, 0.02f, 0, BEAM_NORMAL);
        // Hinges: each bottom corner pinned by three joints.
        c->tgHingeL[0] = add_beam(c, BL, T[P_RKL], 500000.0f, 1e9f, 0.35f, BEAM_JOINT);
        c->tgHingeL[1] = add_beam(c, BL, T[P_FL], 500000.0f, 1e9f, 0.35f, BEAM_JOINT);
        c->tgHingeL[2] = add_beam(c, BL, U[P_RKL], 500000.0f, 1e9f, 0.35f, BEAM_JOINT);
        c->tgHingeR[0] = add_beam(c, BR, T[P_RKR], 500000.0f, 1e9f, 0.35f, BEAM_JOINT);
        c->tgHingeR[1] = add_beam(c, BR, T[P_FR], 500000.0f, 1e9f, 0.35f, BEAM_JOINT);
        c->tgHingeR[2] = add_beam(c, BR, U[P_RKR], 500000.0f, 1e9f, 0.35f, BEAM_JOINT);
        // Latches at the top corners: weaker, they let go first.
        c->tgLatch[0] = add_beam(c, TL, T[P_BLL], 400000.0f, 1e9f, 0.10f, BEAM_JOINT);
        c->tgLatch[1] = add_beam(c, TL, T[P_TPL], 400000.0f, 1e9f, 0.10f, BEAM_JOINT);
        c->tgLatch[2] = add_beam(c, TL, U[P_BLL], 400000.0f, 1e9f, 0.10f, BEAM_JOINT);
        c->tgLatch[3] = add_beam(c, TR, T[P_BLR], 400000.0f, 1e9f, 0.10f, BEAM_JOINT);
        c->tgLatch[4] = add_beam(c, TR, T[P_TPR], 400000.0f, 1e9f, 0.10f, BEAM_JOINT);
        c->tgLatch[5] = add_beam(c, TR, U[P_BLR], 400000.0f, 1e9f, 0.10f, BEAM_JOINT);
        // Rubber stops on the bed sides: the gate can't swing in past closed.
        add_beam(c, TL, U[P_RKL], 300000.0f, 1e9f, 0, BEAM_STOP);
        add_beam(c, TR, U[P_RKR], 300000.0f, 1e9f, 0, BEAM_STOP);
        // Check straps: cables that go taut when the gate is folded down level.
        for (int s = 0; s < 2; s++) {
            int top = s ? TR : TL, anchor = s ? U[P_TPR] : U[P_TPL];
            V3 hinge = L[s ? BR : BL], rel = vsub(L[top], hinge);
            V3 open = vadd(hinge, v3(-sqrtf(rel.x * rel.x + rel.y * rel.y), 0, rel.z));
            int bi = add_beam(c, top, anchor, 300000.0f, 1e9f, 0.15f, BEAM_CABLE);
            if (bi >= 0) c->b[bi].rest = c->b[bi].rest0 = vlen(vsub(open, L[anchor]));
            c->tgStrap[s] = bi;
        }
        V3 ref = v3(xT, 0.45f, 0);
        add_quad(c, BL, BR, TR, TL, SURF_BODY, -1, 15, ref);
        add_quad(c, TL, TR, MR, ML, SURF_TRIM, -1, 0, ref);
        add_quad(c, BL, ML, MR, BR, SURF_TRIM, -1, 0, ref);
        add_tri(c, BL, TL, ML, SURF_TRIM, -1, 0, ref);
        add_tri(c, BR, MR, TR, SURF_TRIM, -1, 0, ref);
        c->tgNode[0] = TL; c->tgNode[1] = TR; c->tgNode[2] = BL; c->tgNode[3] = BR;
        c->tailgate = TG_LATCHED;
    } else c->tailgate = TG_NONE;

    // ---- lights
    if (D->lightStyle == 2) {
        // lamps are render-only details
    } else if (D->lightStyle == 0) {                            // full-width bars
        add_light(c, R[0][P_TPL], R[0][P_TPR], R[0][P_BLL], R[0][P_BLR], 0.45f, 0, 1, 1.0f, 0);
        add_light(c, c->tgNode[0], c->tgNode[1], c->tgNode[2], c->tgNode[3], 0.09f, 0, 1, -1.0f, 1);
    } else {                                                    // headlamps and tail-light clusters at the corners
        // Slim headlamps along the top of the front fascia, tail lamps across the top of the rear.
        add_light(c, R[0][P_TPL], R[0][P_TPR], R[0][P_BLL], R[0][P_BLR], 0.85f, 0.00f, 0.30f, 1.0f, 0);
        add_light(c, R[0][P_TPL], R[0][P_TPR], R[0][P_BLL], R[0][P_BLR], 0.85f, 0.70f, 1.00f, 1.0f, 0);
        add_light(c, T[P_TPL], T[P_TPR], T[P_BLL], T[P_BLR], 0.70f, 0.00f, 0.30f, -1.0f, 1);
        add_light(c, T[P_TPL], T[P_TPR], T[P_BLL], T[P_BLR], 0.70f, 0.70f, 1.00f, -1.0f, 1);
    }

    // ---- attachment points for render-only details
    for (int i = 0; i < 4; i++) c->mirrorNode[i] = c->spoilerNode[i] = -1;
    if (D->mirrorRing >= 0) {
        int m = D->mirrorRing;
        c->mirrorNode[0] = R[m][P_BLL]; c->mirrorNode[1] = R[m][P_BLR];
        c->mirrorNode[2] = R[m + 1][P_BLL]; c->mirrorNode[3] = R[m + 1][P_BLR];
    }
    if (D->spoilerRing >= 1) {
        int sr = D->spoilerRing;
        c->spoilerNode[0] = R[sr][P_TPL]; c->spoilerNode[1] = R[sr][P_TPR];
        c->spoilerNode[2] = R[sr - 1][P_TPL]; c->spoilerNode[3] = R[sr - 1][P_TPR];
    }

    // Pillars: the windshield's side edges (roof-edge nodes over its glazed gaps) and the B-pillar ring.
    c->naPillar = 0;
    for (int r = 0; r + 1 < nr && c->naPillar < 7; r++)
        if (ST[r].topPanel == 0) {
            if (!c->naPillar) { c->aPillar[0][0] = R[r][P_TPL]; c->aPillar[1][0] = R[r][P_TPR]; c->naPillar = 1; }
            c->aPillar[0][c->naPillar] = R[r + 1][P_TPL]; c->aPillar[1][c->naPillar] = R[r + 1][P_TPR]; c->naPillar++;
        }
    c->bPillar[0] = R[D->bRing][P_BLL]; c->bPillar[1] = R[D->bRing][P_TPL];
    c->bPillar[2] = R[D->bRing][P_BLR]; c->bPillar[3] = R[D->bRing][P_TPR];

    // ---- place in the world
    for (int n = 0; n < c->nn; n++) c->rest[n] = L[n];
    float cy = cosf(yaw), sy = sinf(yaw);
    for (int n = 0; n < c->nn; n++) {
        V3 l = L[n];
        c->n[n].p = v3(pos.x + l.x * cy + l.z * sy, pos.y + l.y, pos.z - l.x * sy + l.z * cy);
        c->n[n].v = v3(0, 0, 0);
    }

    // ---- wheels: FL, FR, RL, RR on the floor-edge nodes at the axle bulkheads
    c->nw = D->axleR2 >= 0 ? 6 : 4;
    for (int w = 0; w < c->nw; w++) {
        int left = (w % 2 == 0), ring = w < 2 ? D->axleF : w < 4 ? D->axleR : D->axleR2;
        Wheel *W = &c->w[w];
        W->mount = R[ring][left ? P_FL : P_FR];
        W->upper = R[ring][left ? P_RKL : P_RKR];
        float track = (w >= 2 && D->trackHalfR > 0) ? D->trackHalfR : D->trackHalf;
        W->off = (left ? -1.0f : 1.0f) * (track - D->floorHalf);
        W->front = w < 2;
        W->driveShare = (W->front ? D->driveFront : 1.0f - D->driveFront) / (W->front ? 2.0f : (float)(c->nw - 2));
    }
    car_update_frame(c);
    for (int w = 0; w < c->nw; w++) {
        Wheel *W = &c->w[w];
        W->hub = vsub(vadd(c->n[W->mount].p, vscale(c->right, W->off)), vscale(c->up, D->suspRest));
    }
}
