/* Input-only autopilot for the play-test builds (make AUTOPLAY=1..4).
 * It only writes stick and button state, exactly as a controller would; nothing teleports.
 * Routes are the ones the browser prototype's tests/playtest_input.py proved, one per final crate.
 */
#ifdef AUTOPLAY
#include "game.h"

typedef struct { float x, z; bool j; float jd, y, r; } WP;
#define W(x, z) {x, z, false, 0, -99, 0}
#define J(x, z, y) {x, z, true, 0, y, 0}
#define JD(x, z, y, jd) {x, z, true, jd, y, 0}

#define POND_IN  W(0, 7.6f), J(0, 4.4f, .35f), J(0, 1.6f, .55f)
#define POND_OUT J(0, 4.4f, .35f), J(0, 7.6f, 0)
#define STAIRS   W(-14, -1), W(-17.4f, -3.3f), J(-17.4f, -5.9f, 1.3f), J(-17.4f, -8.3f, 2.6f), J(-17.4f, -10.7f, 3.9f), \
                 J(-17.4f, -13.4f, 5.1f), JD(-17.4f, -18.4f, 6, 4.2f), W(-19.0f, -18.6f), W(-6, -18.6f), W(0, -18.6f)
#define CAT_DOWN W(10.9f, -18.6f), W(10.9f, -15.6f), W(10.9f, -12)
#define DECK     W(11.2f, 3.4f), JD(13.0f, 6.0f, 1.3f, 2.8f), JD(15.8f, 6.4f, 1.8f, 2.6f), W(18.4f, 9.6f)
#define DECK_OUT W(15.2f, 6.2f), W(13.0f, 6.0f), W(10.4f, 6.0f), W(7, 6.5f)
#define AIRLOCK  W(0, 15), W(0, 18.6f)
#define END {0, 0, false, 0, -99, -1}

static const WP ROUTE_DECK[] = { W(0, 13), POND_IN, POND_OUT, W(-8, 7.6f), STAIRS, CAT_DOWN, W(12.5f, -4), DECK, DECK_OUT, W(4, 13), AIRLOCK, END };
static const WP ROUTE_CATWALK[] = { W(12.5f, 12), DECK, DECK_OUT, W(0, 7.6f), POND_IN, POND_OUT, W(-8, 7.6f), STAIRS, CAT_DOWN, W(-8, -6), W(-8, 7.6f), W(0, 13), AIRLOCK, END };
static const WP ROUTE_POND[] = { W(-8, 7.6f), STAIRS, CAT_DOWN, W(12.5f, -4), DECK, DECK_OUT, POND_IN, POND_OUT, AIRLOCK, END };
static const WP ROUTE_FALL[] = { W(-3, 7.6f), W(-3.5f, 1.0f), W(-3, 9), END };
/* 5: camera torture test - sprint straight at the lens into the back wall, out and back */
static const WP ROUTE_CAM[] = { W(0, 7), W(0, 19.5f), W(-6, 12), W(-6, 19.6f), W(6, 19.6f), W(0, 9), W(0, 19.6f), END };
static const WP ROUTE_IDLE[] = { END };
static const WP *ROUTES[] = { ROUTE_DECK, ROUTE_DECK, ROUTE_CATWALK, ROUTE_POND, ROUTE_FALL, ROUTE_CAM, ROUTE_IDLE };

int BOT_ROUTE = AUTOPLAY;
static int idx; static bool jumped; static float jt, gT, zT, stuckT, lastD;

void bot_think(float dt) {
  static float logT;
  if (R.t < 0.05f) { idx = 0; jumped = false; stuckT = 0; }
  logT += dt;
  if (logT > 3) { logT = 0; debugf("CAM t=%.1f P=(%.1f %.1f %.1f) cam=(%.1f %.1f %.1f) yaw=%.2f dist=%.1f\n", R.t, P.x, P.y, P.z, R.camX, R.camY, R.camZ, R.camYaw, R.camDist); }
  const WP *route = ROUTES[BOT_ROUTE];
  const WP *w = &route[idx];
  IN.sx = IN.sy = 0; IN.pa = IN.pb = IN.pz = false; IN.holdA = false;
#ifdef TRAILER
  /* trailer: once the power is cut, stand and fight the Leshy until it flees */
  if (R.incident && !R.leshyBeaten && LES.mode != LS_GONE && LES.mode != LS_FLEE && LES.mode != LS_DROP && R.incidentT > 1.5f &&
      hyp2(LES.b.x - P.x, LES.b.z - P.z) < 7.5f && fabsf(LES.b.y - P.y) < 1.5f) {
    float lx = LES.b.x - P.x, lz = LES.b.z - P.z, ld = hyp2(lx, lz);
    float aim = atan2f(lx, lz); bool facing = fabsf(angdiff(R.face, aim)) < 0.45f;
    float fx = -sinf(R.camYaw), fz = -cosf(R.camYaw), rx = -fz, rz = fx;
    float want = LES.mode == LS_STAGGER ? 1.6f : 4.5f;
    float s = ld > want + 0.4f ? 1 : ld < want - 0.8f ? -0.6f : 0.25f;
    float mx = lx / fmaxf(ld, 1e-3f) * s, mz = lz / fmaxf(ld, 1e-3f) * s;
    IN.sx = mx * rx + mz * rz; IN.sy = mx * fx + mz * fz;
    if (LES.mode == LS_STAGGER && ld < 2.8f && facing && R.att <= 0) IN.pb = true;
    else if (LES.mode != LS_STAGGER && ld < 10 && facing && R.energy >= 25) { zT -= dt; if (zT <= 0) { IN.pz = true; zT = 0.5f; } }
    return;
  }
#endif
  if (w->r < 0) return;
  float dx = w->x - P.x, dz = w->z - P.z, d = hyp2(dx, dz);
  bool yOK = w->y < -50 || P.y > w->y - 0.3f;
  if (d < 0.7f && (P.grounded || !w->j) && yOK) {
    idx++; jumped = false; jt = 0; gT = 0; stuckT = 0;
    debugf("BOT wp %d reached at (%.1f %.1f %.1f) t=%.1f crates=%d hp=%d\n", idx, P.x, P.y, P.z, R.t, R.crates, R.hp);
    return;
  }
  /* fight anything in the way: blast, then flail */
  int near = -1; float nd = 1e9f;
  for (int i = 0; i < GOBLIN_COUNT; i++) {
    Goblin *g = &GOB[i];
    if (!g->active || g->down) continue;
    float q = hyp2(g->b.x - P.x, g->b.z - P.z);
    if (q < nd && fabsf(g->b.y - P.y) < 1.6f) { nd = q; near = i; }
  }
  zT -= dt;
  if (near >= 0 && nd < 2.4f && P.grounded && !w->j) {
    dx = GOB[near].b.x - P.x; dz = GOB[near].b.z - P.z; d = fmaxf(hyp2(dx, dz), 1e-3f);
    if (R.att <= 0 && fabsf(angdiff(R.face, atan2f(dx, dz))) < 0.5f) IN.pb = true;
  } else if (near >= 0 && nd < 7 && GOB[near].stun <= 0 && zT <= 0 && R.energy >= 25 &&
             fabsf(angdiff(R.face, atan2f(GOB[near].b.x - P.x, GOB[near].b.z - P.z))) < 0.5f) {
    zT = 0.6f; IN.pz = true;
  }
  /* cages on the way get smashed */
  for (int i = 0; i < 3; i++) {
    Cage *c = &CAGES[i];
    if (!c->open && hyp2(c->x - P.x, c->z - P.z) < 2.6f && fabsf(c->y - P.y) < 1 && R.att <= 0) {
      float a = atan2f(c->x - P.x, c->z - P.z);
      if (fabsf(angdiff(R.face, a)) < 0.6f) IN.pb = true; else { dx = c->x - P.x; dz = c->z - P.z; d = hyp2(dx, dz); }
    }
  }
  float fx = -sinf(R.camYaw), fz = -cosf(R.camYaw), rx = -fz, rz = fx;
  float mx = dx / fmaxf(d, 1e-3f), mz = dz / fmaxf(d, 1e-3f);
  float mag = (w->j && !P.grounded) ? clampf(d / 1.4f, 0.2f, 1) : 1;
  IN.sx = (mx * rx + mz * rz) * mag;
  IN.sy = (mx * fx + mz * fz) * mag;
  if (w->j) {
    if (P.grounded) gT += dt; else gT = 0;
    float jd = w->jd > 0 ? w->jd : 2.9f;
    if (!jumped && P.grounded && d < jd) { IN.pa = true; jumped = true; jt = 0.42f; }
    else if (jumped && P.grounded && gT > 0.4f && (d > 1 || !yOK)) jumped = false;
  }
  jt = fmaxf(0, jt - dt); IN.holdA = jt > 0;
  stuckT += dt;
  if (stuckT > 12) { debugf("BOT stuck at wp %d (%.1f %.1f %.1f)\n", idx, P.x, P.y, P.z); stuckT = -1000; }
}
#endif
