// Tyre spray.
#include "gfx/spray.h"
#include "core/util.h"
#include "gfx/mesh.h"
#include "gfx/weather.h"
#include "gfx/precip.h"

Spray spray[MAX_SPRAY];
static int sprayHead;

void init_spray(void) {
    Image im = GenImageGradientRadial(64, 64, 0.0f, (Color){255, 255, 255, 255}, (Color){255, 255, 255, 0});
    softTex = LoadTextureFromImage(im);
    UnloadImage(im);
    SetTextureFilter(softTex, TEXTURE_FILTER_BILINEAR);
}

// Mist thrown up behind each tyre on a wet road, more with speed.
void emit_spray(const World *w, float dt) {
    if (!weather) return;
    for (int ci = 0; ci < w->ncars; ci++) {
        const Car *c = &w->cars[ci];
        if (!c->active) continue;
        float sp = vlen(c->vel);
        if (sp < 4.0f) continue;
        for (int i = 0; i < c->nw; i++) {
            const Wheel *W = &c->w[i];
            if (!W->contact) continue;
            float n = sp * dt * (weather == 2 ? 2.2f : 1.4f) * (lroad(W->cp.x, W->cp.z) ? 1.0f : 0.35f);
            int k = (int)n + (frand() < n - (int)n);
            for (int j = 0; j < k; j++) {
                Spray *s = &spray[sprayHead];
                sprayHead = (sprayHead + 1) % MAX_SPRAY;
                V3 back = vscale(c->fwd, -c->def->wheelR * 0.9f);
                s->p = vadd(vadd(W->cp, back), v3(0, 0.12f, 0));
                s->v = vadd(vscale(c->vel, 0.55f + 0.2f * frand()),
                            v3((frand() - 0.5f) * 2.5f, 1.0f + frand() * 2.2f, (frand() - 0.5f) * 2.5f));
                s->v = vadd(s->v, vscale(c->right, (i % 2 ? 1.0f : -1.0f) * frand() * 1.5f));
                s->max = s->life = 0.5f + 0.7f * frand();
                s->size = 0.25f + 0.25f * frand();
            }
        }
    }
}

void update_spray(float dt) {
    for (int i = 0; i < MAX_SPRAY; i++) {
        Spray *s = &spray[i];
        if (s->life <= 0) continue;
        s->life -= dt;
        s->v = vscale(s->v, 1.0f - fminf(dt * 2.6f, 0.9f));     // air drag stops the mist quickly
        s->v.y -= 2.5f * dt;
        s->p = vadd(s->p, vscale(s->v, dt));
        s->size += dt * 1.6f;
        float g = lth(s->p.x, s->p.z) + 0.05f;
        if (s->p.y < g) { s->p.y = g; s->v.y = 0; }
    }
}

void draw_spray(Camera3D cam) {
    for (int i = 0; i < MAX_SPRAY; i++) {
        const Spray *s = &spray[i];
        if (s->life <= 0) continue;
        float a = s->life / s->max;
        unsigned char al = (unsigned char)(70 * a * a);
        DrawBillboard(cam, softTex, RV(s->p), s->size, (Color){200, 208, 220, al});
    }
}
