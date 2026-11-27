// Walking about on foot.
#include "game/walker.h"
#include "gfx/mesh.h"
#include "game/state.h"

V3 me_fwd(void) { return v3(cosf(me.hdg), 0, sinf(me.hdg)); }
int me_blocked(const World *w, float x, float z, float y) {
    for (float h = 0.45f; h < 1.7f; h += 0.6f)
        for (int k = 0; k < 4; k++) {
            float a = k * 1.5707963f;
            if (world_point_solid(w, v3(x + 0.28f * cosf(a), y + h, z + 0.28f * sinf(a)))) return 1;
        }
    return 0;
}
void me_place(const World *w, V3 p, float hdg) {
    me.p = v3(p.x, fmaxf(lth(p.x, p.z), p.y), p.z); me.v = v3(0, 0, 0);
    me.hdg = hdg; me.phase = 0; me.down = 0; me.ground = 1;
    (void)w;
}
void me_update(World *w, float dt, float turn, float walk, int run, int jump) {
    if (dt <= 0) return;
    if (me.down > 0) { me.down -= dt; turn = walk = 0; jump = 0; run = 0; }
    me.hdg += turn * 2.6f * dt;
    float g = lth(me.p.x, me.p.z);
    int water = lsea(me.p.x, me.p.z) > 0 && g < AP_SEA_Y - 1.4f;
    float want = walk > 0 ? (run ? 6.2f : 1.9f) : walk < 0 ? -1.3f : 0.0f;
    if (water) want *= 0.6f;
    V3 f = me_fwd();
    float k = fminf(1.0f, dt * (me.ground || water ? 9.0f : 1.0f));          // little steering in the air
    me.v.x += (f.x * want - me.v.x) * k; me.v.z += (f.z * want - me.v.z) * k;
    if (water) { me.v.y = (AP_SEA_Y - 1.25f - me.p.y) * 3.0f; me.swim = 1; }
    else { me.v.y -= 9.81f * dt; me.swim = 0; }
    if (jump && me.ground && !water) me.v.y = 4.3f;
    float nx = me.p.x + me.v.x * dt, nz = me.p.z + me.v.z * dt;
    if (!me_blocked(w, nx, nz, me.p.y)) { me.p.x = nx; me.p.z = nz; }        // slide along walls
    else if (!me_blocked(w, nx, me.p.z, me.p.y)) { me.p.x = nx; me.v.z = 0; }
    else if (!me_blocked(w, me.p.x, nz, me.p.y)) { me.p.z = nz; me.v.x = 0; }
    else { me.v.x = me.v.z = 0; }
    me.p.y += me.v.y * dt;
    g = lth(me.p.x, me.p.z);
    me.ground = me.p.y <= g + 0.02f;
    if (me.p.y < g) { me.p.y = g; if (me.v.y < 0) me.v.y = 0; }
    float sp = sqrtf(me.v.x * me.v.x + me.v.z * me.v.z);
    me.phase += sp * dt * (sp > 3.0f ? 2.2f : 3.1f);
    // A car going faster than a jog that reaches you knocks you flying.
    for (int i = 0; i < w->ncars && me.down <= 0; i++) {
        const Car *c = &w->cars[i];
        if (!c->active || vlen(c->vel) < 4.0f) continue;
        V3 q = vadd(me.p, v3(0, 0.9f, 0));
        if (q.x < c->bmin.x - 0.2f || q.x > c->bmax.x + 0.2f || q.z < c->bmin.z - 0.2f || q.z > c->bmax.z + 0.2f || q.y > c->bmax.y + 0.3f) continue;
        V3 d = vsub(q, c->pos); d.y = 0;
        if (vdot(d, c->vel) < -1.0f) continue;                                  // it is driving away from you
        me.v = vadd(vscale(c->vel, 0.9f), v3(0, 3.0f + 0.1f * vlen(c->vel), 0));
        me.p.y += 0.1f; me.down = 2.5f; me.ground = 0;
        audio_play(SND_CRASH, fminf(0.6f, vlen(c->vel) * 0.03f), q.x, q.y, q.z);
    }
}
