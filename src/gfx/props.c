// Street lamps and traffic signals: solid poles that can be knocked over, and signal lamps.
#include "gfx/props.h"
#include "core/util.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"
#include "gfx/city.h"

Pole poles[MAX_POLES];
int nPoles, sigPole[MAX_SIGNALS];
static World *poleWorld;
int signal_down(int i) {                 // has this traffic signal been knocked over?
    if (i >= MAX_SIGNALS || sigPole[i] < 0 || !poleWorld) return 0;
    const Pole *P = &poles[sigPole[i]];
    return P->tree >= 0 && poleWorld->tree[P->tree].broken;
}
void pole_mesh(MeshB *m, float x, float z, float dx, float dz) {
    float g = lth(x, z);
    Color pole = {58, 60, 64, 255};
    box_shell(m, v3(x - 0.09f, g - 0.3f, z - 0.09f), v3(x + 0.09f, g + 6.6f, z + 0.09f), pole, pole);
    float hx = x + dx * 1.5f, hz = z + dz * 1.5f;
    box_shell(m, v3(fminf(x, hx) - 0.05f, g + 6.45f, fminf(z, hz) - 0.05f), v3(fmaxf(x, hx) + 0.05f, g + 6.55f, fmaxf(z, hz) + 0.05f), pole, pole);
    box_shell(m, v3(hx - 0.32f, g + 6.3f, hz - 0.18f), v3(hx + 0.32f, g + 6.5f, hz + 0.18f), pole, pole);
    V3 l0 = v3(hx - 0.28f, g + 6.29f, hz - 0.14f), l1 = v3(hx + 0.28f, g + 6.29f, hz - 0.14f);
    V3 l2 = v3(hx + 0.28f, g + 6.29f, hz + 0.14f), l3 = v3(hx - 0.28f, g + 6.29f, hz + 0.14f);
    mb_quad(&GLOW, l0, l1, l2, l3, LAMP, v3(0, 1e4f, 0)); 
    ground_pool(v3(hx, 0, hz), 8.0f, scale_col(LAMP, 0.36f));
}

// A traffic signal: pole, mast arm and housing, drawn relative to `o` (zero for its place in the world).
void signal_mesh(MeshB *m, int i, V3 o) {
    V3 head, face, pole; int st;
    traffic_signal(i, &head, &face, &pole, &st);
    head = vsub(head, o); pole = vsub(pole, o);
    Color metal = {48, 50, 54, 255}, housing = {30, 30, 32, 255};
    float top = pole.y + 6.0f;
    box_shell(m, v3(pole.x - 0.1f, pole.y - 0.3f, pole.z - 0.1f), v3(pole.x + 0.1f, top, pole.z + 0.1f), metal, metal);
    box_shell(m, v3(fminf(pole.x, head.x) - 0.05f, top - 0.25f, fminf(pole.z, head.z) - 0.05f),
              v3(fmaxf(pole.x, head.x) + 0.05f, top - 0.15f, fmaxf(pole.z, head.z) + 0.05f), metal, metal);
    V3 side = v3(-face.z, 0, face.x);
    V3 c0 = vsub(vsub(head, vscale(side, 0.2f)), vscale(face, 0.14f)), c1 = vadd(vadd(head, vscale(side, 0.2f)), vscale(face, 0.14f));
    box_shell(m, v3(fminf(c0.x, c1.x), head.y - 0.55f, fminf(c0.z, c1.z)), v3(fmaxf(c0.x, c1.x), head.y + 0.55f, fmaxf(c0.z, c1.z)), housing, housing);
}
// Once per map load: make the lamps and signals solid, and keep what is needed to draw each.
void place_poles(World *w) {
    for (int i = 0; i < nPoles; i++) if (poles[i].hasFallen) UnloadModel(poles[i].fallen);
    poleWorld = w;
    world_add_street_poles(w);
    for (int i = 0; i < MAX_SIGNALS; i++) sigPole[i] = -1;
    nPoles = w->npole;
    for (int i = 0; i < nPoles; i++) {
        const PoleSpot *S = &w->pole[i];
        poles[i] = (Pole){S->x, S->z, S->dx, S->dz, S->tree, 0, {0, 0}, {0, 0}, {0, 0}, S->signal, 0, {0}};
        if (S->signal >= 0) sigPole[S->signal] = i;
    }
}

// A lamp that has been knocked over: the pole, arm and head as one piece, lying where it fell.
static Model poleModel;
void build_pole_model(void) {
    static int built;
    if (built) UnloadModel(poleModel);
    MeshB m = {0};
    Color pole = {58, 60, 64, 255};
    box_shell(&m, v3(-0.09f, 0, -0.09f), v3(0.09f, 6.6f, 0.09f), pole, pole);
    box_shell(&m, v3(-0.05f, 6.45f, -0.05f), v3(1.55f, 6.55f, 0.05f), pole, pole);
    box_shell(&m, v3(1.18f, 6.3f, -0.18f), v3(1.82f, 6.5f, 0.18f), pole, (Color){150, 150, 146, 255});
    poleModel = mb_model(&m);
    built = 1;
}
void draw_fallen_poles(const World *w, Vector3 eye) {
    for (int i = 0; i < nPoles; i++) {
        Pole *P = &poles[i];
        if (P->tree < 0 || !w->tree[P->tree].broken) continue;
        const Tree *t = &w->tree[P->tree];
        float dx = t->x - eye.x, dz = t->z - eye.z;
        if (dx * dx + dz * dz > 300.0f * 300.0f) continue;
        V3 axis = vcross(v3(0, 1, 0), t->fall);
        rlPushMatrix();
        rlTranslatef(t->x, t->y + 0.12f, t->z);
        rlRotatef(t->tilt * RAD2DEG, axis.x, axis.y, axis.z);
        if (P->sig >= 0) {                              // a signal keeps its own shape: mast arm and housing as built
            if (!P->hasFallen) { MeshB f = {0}; signal_mesh(&f, P->sig, v3(t->x, t->y, t->z)); P->fallen = mb_model(&f); P->hasFallen = 1; }
            DrawModel(P->fallen, (Vector3){0, 0, 0}, 1.0f, WHITE);
        } else {
            rlRotatef(atan2f(-P->dz, P->dx) * RAD2DEG, 0, 1, 0);
            DrawModel(poleModel, (Vector3){0, 0, 0}, 1.0f, WHITE);
        }
        rlPopMatrix();
    }
}

// Signal lamps: the lit one bright (it blooms), the others dim.
void draw_signal_lamps(int lit) {
    static const Color LAMP_COL[3] = {{255, 40, 30, 255}, {255, 170, 20, 255}, {40, 255, 120, 255}};
    for (int i = 0; i < traffic_signal_count(); i++) {
        V3 head, face, pole; int st;
        traffic_signal(i, &head, &face, &pole, &st);
        if (signal_down(i)) continue;                     // knocked over: dark
        for (int k = 0; k < 3; k++) {                     // k: 0 red (top), 1 amber, 2 green
            int state = k == 0 ? LIGHT_RED : k == 1 ? LIGHT_YELLOW : LIGHT_GREEN;
            if ((state == st) != lit) continue;
            V3 c = vadd(vadd(head, vscale(face, 0.145f)), v3(0, 0.33f - 0.33f * k, 0));
            DrawCylinderEx(RV(c), RV(vadd(c, vscale(face, 0.01f))), 0.12f, 0.12f, 12, lit ? LAMP_COL[k] : (Color){LAMP_COL[k].r / 5, LAMP_COL[k].g / 5, LAMP_COL[k].b / 5, 255});
        }
    }
}
// A lamp that has just been knocked down goes dark and leaves the baked city mesh.
void refresh_poles(const World *w) {
    static int lastDown = -1;
    if (w->treesDown == lastDown) return;
    lastDown = w->treesDown;
    for (int i = 0; i < nPoles; i++) {
        Pole *P = &poles[i];
        if (P->gone || P->tree < 0 || !w->tree[P->tree].broken) continue;
        blank_range(&city, P->c); blank_range(&cityGlow, P->g); blank_range(&cityPool, P->p);
        P->gone = 1;
    }
}
