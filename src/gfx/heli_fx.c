// Rotor wash and blade strikes.
#include "gfx/heli_fx.h"
#include "core/util.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "gfx/crash_fx.h"
#include "gfx/destruction_fx.h"

// ---- helicopter: rotor wash and blade strikes
static int heliStruck[MAX_PLANES];
void heli_fx(const World *w, float dt) {
    if (dt <= 0) return;
    for (int ai = 0; ai < w->nplanes; ai++) {
        const Airframe *A = &w->air[ai];
        if (A->kind != AC_HELI) continue;
        if (A->strikeT < 0) heliStruck[ai] = 0;
        // Downwash: dust (or spray over the bay) blown out in a ring under the rotor, the lower the more.
        float k = A->rpm * A->rpm * fminf(A->lift, 1.2f) * (1.0f - smoothk(2.0f, 14.0f, A->agl));
        if (k > 0.02f && !A->rotorBroken) {
            V3 hub = A->c.n[A->mast[1]].p;
            float n = 70.0f * k * dt;
            for (int j = (int)n + (frand() < n - (int)n); j > 0; j--) {
                float a = frand() * 6.2831853f, r = 2.5f + 5.5f * frand();
                V3 d = v3(cosf(a), 0, sinf(a));
                V3 p = v3(hub.x + d.x * r, 0, hub.z + d.z * r);
                float g = lth(p.x, p.z), sea = lsea(p.x, p.z) > 0 && g < AP_SEA_Y - 0.2f;
                p.y = (sea ? AP_SEA_Y : g) + 0.3f;
                V3 v = vadd(vscale(d, 7.0f + 9.0f * frand() * k), v3(0, 0.6f + 1.2f * frand(), 0));
                if (sea) fx_emit(FX_SPLASH, p, vscale(v, 0.6f), 0.8f + 0.6f * frand(), 0.6f + 0.8f * frand());
                else fx_emit(FX_DUST, p, v, 1.0f + 1.2f * frand(), 0.8f + 1.0f * frand());
            }
        }
        // The moment the blades hit something: they shatter outward, with sparks.
        if (A->strikeT >= 0 && !heliStruck[ai]) {
            heliStruck[ai] = 1;
            V3 hub = A->c.n[A->mast[1]].p;
            audio_play(SND_ROTOR, 1.0f, hub.x, hub.y, hub.z);
            for (int b = 0; b < 14; b++) {
                float a = frand() * 6.2831853f;
                V3 d = vadd(vscale(A->fwd, cosf(a)), vscale(A->right, sinf(a)));
                V3 p = vadd(hub, vscale(d, 1.0f + 4.0f * frand()));
                debris_spawn(p, vadd(vadd(vscale(d, 18.0f + 30.0f * frand()), v3(0, 3.0f + 6.0f * frand(), 0)), A->vel), 0.12f + 0.25f * frand(), (Color){52, 54, 58, 255});
            }
            for (int q = 0; q < 60; q++) fx_emit(FX_SPARK, vadd(hub, frand3(3.0f)), vadd(A->vel, frand3(14.0f)), 0.3f + 0.5f * frand(), 0.08f + 0.08f * frand());
            for (int q = 0; q < 20; q++) fx_emit(FX_DUST, vadd(hub, frand3(4.0f)), frand3(3.0f), 1.5f + frand(), 1.5f + 1.5f * frand());
        }
    }
}
