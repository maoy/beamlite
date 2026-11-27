// Flying glass.
#include "gfx/shards.h"
#include "core/util.h"
#include "gfx/mesh.h"

#define MAX_SHARD 1600
typedef struct { V3 p, v; float life, s; } Shard;
static Shard shards[MAX_SHARD];
int shardHead, shardCount;

void spawn_glass(const Car *c, unsigned mask) {
    for (int i = 0; i < c->nt; i++) {
        const Tri *t = &c->t[i];
        if (t->panel < 0 || !(mask >> t->panel & 1)) continue;
        V3 a = c->n[t->v[0]].p, b = c->n[t->v[1]].p, d = c->n[t->v[2]].p;
        V3 v = vscale(vadd(vadd(c->n[t->v[0]].v, c->n[t->v[1]].v), c->n[t->v[2]].v), 1.0f / 3.0f);
        for (int k = 0; k < 14; k++) {
            float u = frand(), w = frand();
            if (u + w > 1) { u = 1 - u; w = 1 - w; }
            Shard *s = &shards[shardHead];
            s->p = vadd(a, vadd(vscale(vsub(b, a), u), vscale(vsub(d, a), w)));
            s->v = vadd(v, v3((frand() - 0.5f) * 5, frand() * 2.5f, (frand() - 0.5f) * 5));
            s->life = 3.0f + 3.0f * frand();
            s->s = 0.02f + 0.04f * frand();
            shardHead = (shardHead + 1) % MAX_SHARD;
            if (shardCount < MAX_SHARD) shardCount++;
        }
    }
}

void update_shards(float dt) {
    for (int i = 0; i < shardCount; i++) {
        Shard *s = &shards[i];
        if (s->life <= 0) continue;
        s->life -= dt;
        s->v.y -= 9.81f * dt;
        s->p = vadd(s->p, vscale(s->v, dt));
        float gh = lth(s->p.x, s->p.z) + 0.01f;
        if (s->p.y < gh) { s->p.y = gh; s->v.y *= -0.25f; s->v.x *= 0.5f; s->v.z *= 0.5f; }
    }
}

void draw_shards(void) {
    for (int i = 0; i < shardCount; i++) {
        const Shard *s = &shards[i];
        if (s->life <= 0) continue;
        unsigned char a = (unsigned char)(220 * fminf(1.0f, s->life));
        DrawCubeV(RV(s->p), (Vector3){s->s, s->s * 0.3f, s->s}, (Color){200, 225, 240, a});
    }
}
