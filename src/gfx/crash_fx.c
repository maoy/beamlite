// Dust, smoke, fire, sparks and splashes.
#include "gfx/crash_fx.h"
#include "core/util.h"
#include "gfx/mesh.h"
#include "gfx/destruction_fx.h"
#include "gfx/precip.h"

typedef struct { V3 p, v; float life, max, size; unsigned char kind; } Fx;
#define MAX_FX 4000
static Fx fx[MAX_FX];
static int fxHead;
float fireT[MAX_PLANES];
static int wasWrecked[MAX_PLANES];
static int inSea[MAX_PLANES];           // sound: already splashed down
float sndScrape;                 // sound: airframes dragging along the ground this frame (gain at the listener)

void fx_emit(int kind, V3 p, V3 v, float life, float size) {
    Fx *f = &fx[fxHead];
    fxHead = (fxHead + 1) % MAX_FX;
    f->kind = (unsigned char)kind; f->p = p; f->v = v; f->life = f->max = life; f->size = size;
}
V3 frand3(float s) { return v3((frand() - 0.5f) * 2 * s, (frand() - 0.5f) * 2 * s, (frand() - 0.5f) * 2 * s); }
void fx_clear(void) { for (int i = 0; i < MAX_FX; i++) fx[i].life = 0; for (int i = 0; i < MAX_PLANES; i++) { fireT[i] = 0; wasWrecked[i] = 0; } }

// The fireball when an aircraft hits something at speed: the fuel going up all at once, rolling on
// with the speed it had, pieces of skin thrown out, and spray if it went into the water.
static void airframe_fireball(const Airframe *A) {
    int heli = A->kind == AC_HELI;
    float s = heli ? 0.6f : 1.0f;
    V3 o = A->blastP, carry = vscale(A->vel, 0.35f);
    audio_play(SND_EXPLODE, 1.0f, o.x, o.y, o.z);
    for (int k = 0; k < (int)(420 * s); k++) {
        V3 d = vnorm(v3(frand() - 0.5f, 0.15f + 0.85f * frand(), frand() - 0.5f));
        fx_emit(FX_FIRE, vadd(o, vscale(d, 5.0f * s * frand())), vadd(carry, vscale(d, (8.0f + 22.0f * frand()) * s)), 1.0f + 1.6f * frand(), (4.0f + 6.0f * frand()) * s);
    }
    for (int k = 0; k < (int)(160 * s); k++) {
        V3 d = vnorm(v3(frand() - 0.5f, 0.4f + 0.6f * frand(), frand() - 0.5f));
        fx_emit(FX_SMOKE, vadd(o, vscale(d, 7.0f * s * frand())), vadd(vscale(carry, 0.5f), vscale(d, 4.0f + 9.0f * frand())), 7.0f + 7.0f * frand(), (5.0f + 6.0f * frand()) * s);
    }
    for (int k = 0; k < 90; k++) fx_emit(FX_SPARK, o, vadd(carry, frand3(30.0f * s)), 0.6f + 0.9f * frand(), 0.14f);
    Color skin = {226, 228, 232, 255}, dark = {60, 62, 66, 255};
    for (int k = 0; k < (int)(180 * s); k++) {
        V3 d = vnorm(v3(frand() - 0.5f, 0.3f + 0.7f * frand(), frand() - 0.5f));
        debris_spawn(vadd(o, frand3(6.0f * s)), vadd(carry, vscale(d, 8.0f + 18.0f * frand())), 0.2f + 0.5f * frand(), k & 1 ? skin : dark);
    }
    if (lsea(o.x, o.z) > 0 && lth(o.x, o.z) < AP_SEA_Y && o.y < AP_SEA_Y + 6.0f)
        for (int k = 0; k < 160; k++)
            fx_emit(FX_SPLASH, v3(o.x + (frand() - 0.5f) * 20.0f * s, AP_SEA_Y + 0.1f, o.z + (frand() - 0.5f) * 20.0f * s), vadd(vscale(carry, 0.4f), v3(0, 8.0f + 14.0f * frand(), 0)), 1.5f + 1.5f * frand(), 1.5f + 2.0f * frand());
}

unsigned emit_crash_fx(World *w, float dt) {
    unsigned blew = 0;
    sndScrape = 0;
    if (dt <= 0) return 0;
    for (int ai = 0; ai < w->nplanes; ai++) {
        Airframe *A = &w->air[ai];
        const Car *c = &A->c;
        if (!A->wrecked) { wasWrecked[ai] = 0; fireT[ai] = 0; }
        if (A->blastNew) {
            A->blastNew = 0; blew |= 1u << ai;
            wasWrecked[ai] = 1; fireT[ai] = 90.0f;
            airframe_fireball(A);
        }
        if (A->asleep) continue;
        int onLand = 0, touching = 0, wet = 0;
        float drag = 0;
        for (int i = 0; i < c->nn; i++) {
            const Node *N = &c->n[i];
            float sp = vlen(N->v);
            if (sp < 4.0f) continue;
            float g = lth(N->p.x, N->p.z);
            int sea = g < AP_SEA_Y - 0.2f && lsea(N->p.x, N->p.z) > 0;
            if (sea) {
                if (N->p.y > AP_SEA_Y + 0.5f || N->p.y < AP_SEA_Y - 2.5f) continue;
                touching++; wet++;
                float n = sp * 0.5f * dt;
                for (int k = (int)n + (frand() < n - (int)n); k > 0; k--)
                    fx_emit(FX_SPLASH, v3(N->p.x, AP_SEA_Y + 0.1f, N->p.z), vadd(v3(N->v.x * 0.25f, 3.0f + sp * (0.10f + 0.22f * frand()), N->v.z * 0.25f), frand3(2.0f + sp * 0.05f)), 1.2f + 1.3f * frand(), 0.8f + 1.6f * frand());
            } else {
                if (N->p.y > g + 0.3f) continue;
                touching++; onLand++; drag += sp;
                float n = sp * 0.22f * dt;
                for (int k = (int)n + (frand() < n - (int)n); k > 0; k--)
                    fx_emit(FX_DUST, v3(N->p.x, g + 0.2f, N->p.z), vadd(v3(N->v.x * 0.2f, 1.0f + 2.5f * frand(), N->v.z * 0.2f), frand3(1.5f)), 1.5f + 2.0f * frand(), 1.2f + 1.5f * frand());
                n = sp * 0.30f * dt;
                for (int k = (int)n + (frand() < n - (int)n); k > 0; k--)
                    fx_emit(FX_SPARK, v3(N->p.x, g + 0.1f, N->p.z), vadd(v3(N->v.x * 0.5f, 2.0f + 5.0f * frand(), N->v.z * 0.5f), frand3(4.0f)), 0.4f + 0.6f * frand(), 0.10f + 0.10f * frand());
            }
        }
        if (drag > 0) {                                  // metal on the ground (wheels rolling fast count a little)
            float gl, gr;
            audio_spatial(A->pos.x, A->pos.y, A->pos.z, 30.0f, &gl, &gr);
            sndScrape = fmaxf(sndScrape, 0.5f * (gl + gr) * fminf(1.0f, drag / 400.0f) * (A->wrecked || A->nbroken > 4 ? 1.0f : 0.12f));
        }
        if (wet > 3 && !inSea[ai]) audio_play(SND_SPLASH, fminf(1.0f, 0.3f + vlen(A->vel) / 40.0f), A->pos.x, A->pos.y, A->pos.z);
        inSea[ai] = wet > 3 || (inSea[ai] && wet > 0);
        // Breaking up starts a fuel fire (not if it went gently into the water).
        if (A->wrecked && !wasWrecked[ai]) {
            wasWrecked[ai] = 1;
            if (onLand || A->nbroken > 60) {
                audio_play(SND_EXPLODE, 1.0f, A->pos.x, A->pos.y, A->pos.z);
                fireT[ai] = 75.0f;
                for (int k = 0; k < 90; k++) fx_emit(FX_FIRE, vadd(A->pos, frand3(6.0f)), vadd(vscale(A->vel, 0.3f), vadd(frand3(9.0f), v3(0, 7, 0))), 0.7f + 0.9f * frand(), 3.0f + 4.0f * frand());
                for (int k = 0; k < 50; k++) fx_emit(FX_SMOKE, vadd(A->pos, frand3(7.0f)), vadd(vscale(A->vel, 0.2f), vadd(frand3(5.0f), v3(0, 6, 0))), 4.0f + 4.0f * frand(), 4.0f + 4.0f * frand());
            }
        }
        if (fireT[ai] > 0) {
            fireT[ai] -= dt;
            float k = fminf(fireT[ai] / 20.0f, 1.0f);                    // dies down over the last 20 s
            const int hotA[6] = {A->eng[0][0][1], A->eng[1][0][1], A->wing[0][0][0], A->wing[1][0][0], A->wing[0][1][2], A->wing[1][1][2]};
            const int hotH[6] = {A->mast[0], A->ring[4][2], A->ring[4][3], A->ring[3][0], A->ring[3][5], A->ring[4][0]};   // engine bay and fuel tank
            const int *hot = A->kind == AC_HELI ? hotH : hotA;
            for (int q = 0; q < 6; q++) {
                V3 p = c->n[hot[q]].p;
                if (p.y < AP_SEA_Y + 0.2f && lth(p.x, p.z) < AP_SEA_Y) continue;    // under water: out
                float n = 26.0f * k * dt;
                for (int j = (int)n + (frand() < n - (int)n); j > 0; j--)
                    fx_emit(FX_FIRE, vadd(p, frand3(1.2f)), vadd(vscale(c->n[hot[q]].v, 0.5f), v3((frand() - 0.5f) * 1.5f, 2.5f + 2.5f * frand(), (frand() - 0.5f) * 1.5f)), 0.5f + 0.6f * frand(), 1.6f + 1.8f * frand());
                n = 7.0f * (0.4f + 0.6f * k) * dt;
                for (int j = (int)n + (frand() < n - (int)n); j > 0; j--)
                    fx_emit(FX_SMOKE, vadd(p, v3((frand() - 0.5f) * 1.5f, 1.5f, (frand() - 0.5f) * 1.5f)), v3(1.2f + frand(), 3.5f + 2.0f * frand(), 0.6f * frand()), 6.0f + 5.0f * frand(), 2.0f + 1.5f * frand());
            }
        }
        (void)touching;
    }
    return blew;
}

void update_fx(float dt) {
    for (int i = 0; i < MAX_FX; i++) {
        Fx *f = &fx[i];
        if (f->life <= 0) continue;
        f->life -= dt;
        switch (f->kind) {
        case FX_DUST:   f->v = vscale(f->v, 1.0f - fminf(dt * 1.8f, 0.9f)); f->v.y += 0.4f * dt; f->size += 2.2f * dt; break;
        case FX_SPLASH: f->v.y -= 9.81f * dt; f->v = vscale(f->v, 1.0f - fminf(dt * 0.5f, 0.9f)); f->size += 1.5f * dt;
                        if (f->p.y < AP_SEA_Y - 0.2f && f->v.y < 0) f->life = 0; break;
        case FX_SMOKE:  f->v = vscale(f->v, 1.0f - fminf(dt * 0.6f, 0.9f)); f->v.y += 1.2f * dt; f->v.x += 0.5f * dt; f->size += 1.9f * dt; break;
        case FX_STEAM:  f->v = vscale(f->v, 1.0f - fminf(dt * 0.8f, 0.9f)); f->v.y += 0.9f * dt; f->v.x += 0.35f * dt; f->size += 0.9f * dt; break;
        case FX_FIRE:   f->v = vscale(f->v, 1.0f - fminf(dt * 1.5f, 0.9f)); f->v.y += 6.0f * dt; f->size *= 1.0f - fminf(dt * 0.7f, 0.9f); break;
        default:        f->v.y -= 9.81f * dt;
                        { float g = lth(f->p.x, f->p.z) + 0.03f; if (f->p.y < g) { f->p.y = g; f->v.y = fabsf(f->v.y) * 0.4f; } } break;
        }
        f->p = vadd(f->p, vscale(f->v, dt));
    }
}

// Soft sprites: dust, spray and smoke with ordinary blending; flames and sparks added on top (so they bloom).
void draw_fx(Camera3D cam, int glow) {
    for (int i = 0; i < MAX_FX; i++) {
        const Fx *f = &fx[i];
        if (f->life <= 0) continue;
        float a = f->life / f->max;
        if (!glow) {
            if (f->kind == FX_DUST) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){150, 134, 110, (unsigned char)(120 * a)});
            else if (f->kind == FX_SPLASH) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){236, 242, 248, (unsigned char)(170 * a)});
            else if (f->kind == FX_STEAM) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){226, 230, 234, (unsigned char)(70 * fminf(a * 1.5f, 1.0f) * fminf((1.0f - a) * 6.0f, 1.0f))});
            else if (f->kind == FX_SMOKE) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){26, 25, 25, (unsigned char)(190 * fminf(a * 1.6f, 1.0f) * fminf((1.0f - a) * 8.0f + 0.25f, 1.0f))});
        } else {
            if (f->kind == FX_FIRE) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){255, (unsigned char)(90 + 130 * a), (unsigned char)(20 + 60 * a * a), (unsigned char)(200 * fminf(a * 2.0f, 1.0f))});
            else if (f->kind == FX_SPARK) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){255, 200, 110, (unsigned char)(255 * a)});
        }
    }
}
