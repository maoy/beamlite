// The camera: chase, cockpit, walker's eyes, and mouse look.
#include "game/camera.h"
#include "core/util.h"
#include "gfx/mesh.h"
#include "game/customize.h"
#include "game/dev_hooks.h"
#include "game/game.h"
#include "game/state.h"
#include "game/walker.h"

void camera_update(Game *g) {
    Car *pc = &g->world.cars[0];
    Vector2 md = GetMouseDelta();
    int menu = customize_wants_mouse();               // the pointer is on the customize menu
    int dragging = !menu && (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT));
    if (dragging) { g->camYawOff -= md.x * 0.006f; g->camPitch = fminf(fmaxf(g->camPitch + md.y * 0.004f, 0.02f), 1.4f); g->idleOrbit = 0; }
    else if ((g->idleOrbit += g->dt) > 2.5f) g->camYawOff *= 1.0f - fminf(g->dt * 1.5f, 1.0f);
    g->camDist = fminf(fmaxf(g->camDist * (1.0f - (menu ? 0.0f : GetMouseWheelMove()) * 0.08f), 3.5f), 40.0f);

    V3 tgt = vadd(pc->pos, v3(0, 0.8f, 0));
    float hdg = atan2f(pc->fwd.z, pc->fwd.x);
    float hRate = fminf(1.0f, g->dt * (2.0f + fabsf(g->vF) * 0.08f));
    if (player.onFoot && !player.flying) {
        tgt = vadd(player.walker.p, v3(0, 1.25f, 0));
        hdg = player.walker.hdg;
        hRate = fminf(1.0f, g->dt * 3.0f);
    }
    if (player.flying) {
        airframe_update_frame(g->ap);
        tgt = vadd(g->ap->pos, v3(0, player.flying == 2 ? 1.2f : 2.5f, 0));
        hdg = atan2f(g->ap->fwd.z, g->ap->fwd.x);
        hRate = fminf(1.0f, g->dt * 3.0f);
    }
    g->camHeading += wrap_pi(hdg - g->camHeading) * hRate;
    if (player.flying && g->camMode) {                         // nose camera (the helicopter: the pilot's seat, front right)
        V3 eye = player.flying == 2 ? vadd(g->ap->pos, vadd(vadd(vscale(g->ap->fwd, 1.05f), vscale(g->ap->up, 0.42f)), vscale(g->ap->right, 0.36f)))
                             : vadd(g->ap->c.n[g->ap->noseNode].p, vadd(vscale(g->ap->up, 1.3f), vscale(g->ap->fwd, 0.4f)));
        V3 look = vrot(g->ap->fwd, g->ap->up, g->camYawOff);
        look = vrot(look, vnorm(vcross(look, g->ap->up)), -(g->camPitch - 0.28f) * 0.8f);
        g->cam.position = RV(eye);
        g->cam.target = RV(vadd(eye, vscale(look, 10.0f)));
        g->cam.up = RV(g->ap->up);
        g->camPos = g->cam.position;
    } else if (player.flying) {                             // chase: well back, rigidly behind (no lag at 250 kt)
        float a = g->camHeading + PI + g->camYawOff, dist = g->camDist * (player.flying == 2 ? 1.5f : 4.6f);
        V3 want = vadd(tgt, v3(cosf(a) * cosf(g->camPitch) * dist, sinf(g->camPitch) * dist, sinf(a) * cosf(g->camPitch) * dist));
        float gh = fmaxf(lth(want.x, want.z), AP_SEA_Y) + 1.0f;
        if (want.y < gh) want.y = gh;
        g->camPos = RV(want);
        g->cam.position = g->camPos;
        g->cam.target = RV(tgt);
        g->cam.up = (Vector3){0, 1, 0};
    } else if (player.onFoot && g->camMode) {                 // first person: the walker's eyes
        V3 eye = vadd(player.walker.p, v3(0, player.walker.down > 0 ? 0.4f : 1.62f, 0));
        V3 look = vrot(me_fwd(), v3(0, 1, 0), g->camYawOff);
        look = vrot(look, vnorm(vcross(look, v3(0, 1, 0))), -(g->camPitch - 0.28f) * 0.8f);
        g->cam.position = RV(eye); g->cam.target = RV(vadd(eye, vscale(look, 10.0f))); g->cam.up = (Vector3){0, 1, 0};
        g->camPos = g->cam.position;
    } else if (g->camMode == 0) {
        float a = g->camHeading + PI + g->camYawOff, cd = player.onFoot ? fmaxf(g->camDist * 0.42f, 2.6f) : g->camDist;
        V3 want = vadd(tgt, v3(cosf(a) * cosf(g->camPitch) * cd, sinf(g->camPitch) * cd + (player.onFoot ? 0.3f : 0.8f), sinf(a) * cosf(g->camPitch) * cd));
        float gh = lth(want.x, want.z) + 0.5f;
        if (want.y < gh) want.y = gh;
        // Don't let buildings get between the camera and the truck.
        V3 dir = vsub(want, tgt);
        float L = vlen(dir), k = fminf(1.0f, g->dt * 10.0f);
        for (float d = 0.8f; d < L; d += 0.4f)
            if (world_point_solid(&g->world, vadd(tgt, vscale(dir, d / L)))) {
                want = vadd(tgt, vscale(dir, fmaxf(d - 0.7f, 1.5f) / L));
                k = fminf(1.0f, g->dt * 25.0f);
                break;
            }
        g->camPos = (Vector3){g->camPos.x + (want.x - g->camPos.x) * k, g->camPos.y + (want.y - g->camPos.y) * k, g->camPos.z + (want.z - g->camPos.z) * k};
        g->cam.position = g->camPos;
        g->cam.target = RV(tgt);
        g->cam.up = (Vector3){0, 1, 0};
    } else {                                         // dash cam: the driver's eye point, fixed to the body
        V3 eye = car_local_to_world(pc, pc->def->seat);
        V3 look = vrot(pc->fwd, pc->up, g->camYawOff);       // mouse drag looks around the cabin
        look = vrot(look, vnorm(vcross(look, pc->up)), -(g->camPitch - 0.28f) * 0.8f - 0.05f);
        g->cam.position = RV(eye);
        g->cam.target = RV(vadd(eye, vscale(look, 10.0f)));
        g->cam.up = RV(pc->up);
        g->camPos = g->cam.position;
    }
    g->cam.fovy = g->camMode ? 72.0f : 62.0f;
    hooks_camera(g);
}
