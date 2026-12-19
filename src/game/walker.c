// Walking about on foot.
#include "game/walker.h"
#include "gfx/mesh.h"
#include "game/state.h"

// Press F to get out of whatever you are in (a car slowed to a crawl, an aircraft on the ground) and
// walk; F again beside a car, the flyable airliner or the helicopter gets you in. The walker is a
// simple kinematic body: it turns with A/D, walks with W/S (Shift runs), jumps with Space, stands on
// the ground, is stopped by walls and trunks, swims in the sea, and a car that hits it knocks it down.


V3 me_fwd(void) { return v3(cosf(player.walker.hdg), 0, sinf(player.walker.hdg)); }
int me_blocked(const World *w, float x, float z, float y) {
    for (float h = 0.45f; h < 1.7f; h += 0.6f)
        for (int k = 0; k < 4; k++) {
            float a = k * 1.5707963f;
            if (world_point_solid(w, v3(x + 0.28f * cosf(a), y + h, z + 0.28f * sinf(a)))) return 1;
        }
    return 0;
}
void me_place(const World *w, V3 p, float hdg) {
    player.walker.p = v3(p.x, fmaxf(lth(p.x, p.z), p.y), p.z); player.walker.v = v3(0, 0, 0);
    player.walker.hdg = hdg; player.walker.phase = 0; player.walker.down = 0; player.walker.ground = 1;
    (void)w;
}
// The blast throws you like it throws a car (sim/blast.c), though not as hard: a person is not a
// panel to fold, and 24 m/s would send you 50 m. Within a few metres you go a long way and stay down a while.
void me_blast(V3 o) {
    V3 d = vsub(vadd(player.walker.p, v3(0, 0.9f, 0)), o);
    float dn = vlen(d);
    if (dn >= BLAST_R) return;
    float k = (1.0f - dn / BLAST_R) * (1.0f - dn / BLAST_R);
    if (k < 0.03f) return;                                     // at the edge it is only a gust
    V3 out = vnorm(v3(d.x, 0, d.z));
    if (vlen(v3(d.x, 0, d.z)) < 0.1f) out = v3(1, 0, 0);
    player.walker.v = vadd(vscale(out, 2.0f + 12.0f * k), v3(0, 2.5f + 6.0f * k, 0));
    player.walker.p.y += 0.1f; player.walker.ground = 0;
    player.walker.down = fmaxf(player.walker.down, 2.5f + 2.5f * k);
}
void me_update(World *w, float dt, float turn, float walk, int run, int jump) {
    if (dt <= 0) return;
    if (player.walker.down > 0) { player.walker.down -= dt; turn = walk = 0; jump = 0; run = 0; }
    player.walker.hdg += turn * 2.6f * dt;
    float g = lth(player.walker.p.x, player.walker.p.z);
    int water = lsea(player.walker.p.x, player.walker.p.z) > 0 && g < AP_SEA_Y - 1.4f;
    float want = walk > 0 ? (run ? 6.2f : 1.9f) : walk < 0 ? -1.3f : 0.0f;
    if (water) want *= 0.6f;
    V3 f = me_fwd();
    float k = fminf(1.0f, dt * (player.walker.ground || water ? 9.0f : 1.0f));          // little steering in the air
    player.walker.v.x += (f.x * want - player.walker.v.x) * k; player.walker.v.z += (f.z * want - player.walker.v.z) * k;
    if (water) { player.walker.v.y = (AP_SEA_Y - 1.25f - player.walker.p.y) * 3.0f; player.walker.swim = 1; }
    else { player.walker.v.y -= 9.81f * dt; player.walker.swim = 0; }
    if (jump && player.walker.ground && !water) player.walker.v.y = 4.3f;
    float nx = player.walker.p.x + player.walker.v.x * dt, nz = player.walker.p.z + player.walker.v.z * dt;
    if (!me_blocked(w, nx, nz, player.walker.p.y)) { player.walker.p.x = nx; player.walker.p.z = nz; }        // slide along walls
    else if (!me_blocked(w, nx, player.walker.p.z, player.walker.p.y)) { player.walker.p.x = nx; player.walker.v.z = 0; }
    else if (!me_blocked(w, player.walker.p.x, nz, player.walker.p.y)) { player.walker.p.z = nz; player.walker.v.x = 0; }
    else { player.walker.v.x = player.walker.v.z = 0; }
    player.walker.p.y += player.walker.v.y * dt;
    g = lth(player.walker.p.x, player.walker.p.z);
    player.walker.ground = player.walker.p.y <= g + 0.02f;
    if (player.walker.p.y < g) { player.walker.p.y = g; if (player.walker.v.y < 0) player.walker.v.y = 0; }
    float sp = sqrtf(player.walker.v.x * player.walker.v.x + player.walker.v.z * player.walker.v.z);
    player.walker.phase += sp * dt * (sp > 3.0f ? 2.2f : 3.1f);
    // A car going faster than a jog that reaches you knocks you flying.
    for (int i = 0; i < w->ncars && player.walker.down <= 0; i++) {
        const Car *c = &w->cars[i];
        if (!c->active || vlen(c->vel) < 4.0f) continue;
        V3 q = vadd(player.walker.p, v3(0, 0.9f, 0));
        if (q.x < c->bmin.x - 0.2f || q.x > c->bmax.x + 0.2f || q.z < c->bmin.z - 0.2f || q.z > c->bmax.z + 0.2f || q.y > c->bmax.y + 0.3f) continue;
        V3 d = vsub(q, c->pos); d.y = 0;
        if (vdot(d, c->vel) < -1.0f) continue;                                  // it is driving away from you
        player.walker.v = vadd(vscale(c->vel, 0.9f), v3(0, 3.0f + 0.1f * vlen(c->vel), 0));
        player.walker.p.y += 0.1f; player.walker.down = 2.5f; player.walker.ground = 0;
        audio_play(SND_CRASH, fminf(0.6f, vlen(c->vel) * 0.03f), q.x, q.y, q.z);
    }
}
