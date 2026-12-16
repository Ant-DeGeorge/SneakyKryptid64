/* Gameplay: collision, Graul, Redcaps, the Leshy boss, pickups, the lift and the camera.
 * Tuning values come from the browser prototype that was play-tested route by route
 * (Claude/tools/index.src.html v0.3), so the feel matches what was already signed off.
 */
#include "game.h"
#include "level_data.h"

Run R;
Body P;
Goblin GOB[GOBLIN_COUNT];
Cage CAGES[3];
Crate CRATES[3];
Leshy LES;
Bolt BOLTS[MAX_BOLTS];
Animator GRAUL;
float grindyT, grindyX, grindyZ, grindyUp;

/* ---------------- tuning ---------------- */
#define RUN_SPEED 7.2f
#define GRAV 32.0f
#define JUMP_V 12.2f
#define STEP_UP 0.4f
#define LIFT_LO 0.5f
#define LIFT_HI 6.0f
#define LIFT_SPEED 2.1f
#define LIFT_DWELL 1.6f
#define LIFT_TH 0.35f
#define EXTRACT_X 0.0f
#define EXTRACT_Z 19.0f

/* ---------------- collision ---------------- */
#define NSOL (LEVEL_SOLID_COUNT + 1)
#define LIFT_IDX LEVEL_SOLID_COUNT
static AABB SOL[NSOL];

static void sol_init(void) {
  memcpy(SOL, LEVEL_SOLIDS, sizeof(LEVEL_SOLIDS));
  SOL[LIFT_IDX] = (AABB){LIFT_X - 1.3f, 0, LIFT_Z - 1.3f, LIFT_X + 1.3f, LIFT_LO, LIFT_Z + 1.3f, 0};
}

static inline bool overlaps(const Body *b, const AABB *s) {
  return b->x + b->r > s->x0 && b->x - b->r < s->x1 && b->z + b->r > s->z0 && b->z - b->r < s->z1 &&
         b->y + b->h > s->y0 && b->y < s->y1 - 1e-4f;
}

/* Axis-separated box sweep with automatic step-up, same rules as the prototype. Returns true on landing. */
static bool move_body(Body *b, float dx, float dy, float dz) {
  b->x += dx;
  for (int i = 0; i < NSOL; i++) {
    AABB *s = &SOL[i];
    if (!overlaps(b, s)) continue;
    float up = s->y1 - b->y;
    if (b->grounded && up <= STEP_UP && up > 0) b->y = s->y1;
    else b->x = dx > 0 ? s->x0 - b->r - 0.001f : s->x1 + b->r + 0.001f;
  }
  b->z += dz;
  for (int i = 0; i < NSOL; i++) {
    AABB *s = &SOL[i];
    if (!overlaps(b, s)) continue;
    float up = s->y1 - b->y;
    if (b->grounded && up <= STEP_UP && up > 0) b->y = s->y1;
    else b->z = dz > 0 ? s->z0 - b->r - 0.001f : s->z1 + b->r + 0.001f;
  }
  bool was = b->grounded;
  b->grounded = false;
  b->y += dy;
  for (int i = 0; i < NSOL; i++) {
    AABB *s = &SOL[i];
    if (!overlaps(b, s)) continue;
    if (dy <= 0) { b->y = s->y1; b->vy = 0; b->grounded = true; b->ground = i; }
    else { b->y = s->y0 - b->h - 0.001f; b->vy = 0; }
  }
  if (!b->grounded) b->ground = -1;
  return !was && b->grounded;
}

float world_ground_at(float x, float z, float y, float r) {
  float top = -3.0f;
  for (int i = 0; i < NSOL; i++) {
    AABB *s = &SOL[i];
    if (x + r > s->x0 && x - r < s->x1 && z + r > s->z0 && z - r < s->z1 && s->y1 <= y + 0.15f && s->y1 > top) top = s->y1;
  }
  return top;
}

/* segment vs camera-blocking boxes, each grown by CAM_PAD so the lens (and its near plane)
   stops short of a surface instead of grazing it; returns hit fraction (1 = clear) */
#define CAM_PAD 0.4f
static float seg_hit(float ax, float ay, float az, float bx, float by, float bz) {
  float tmin = 1.0f, d[3] = {bx - ax, by - ay, bz - az}, o[3] = {ax, ay, az};
  for (int i = 0; i < LEVEL_SOLID_COUNT; i++) {
    const AABB *q = &SOL[i];
    if (!(q->flags & 1)) continue;
    float lo[3] = {q->x0 - CAM_PAD, q->y0 - CAM_PAD, q->z0 - CAM_PAD}, hi[3] = {q->x1 + CAM_PAD, q->y1 + CAM_PAD, q->z1 + CAM_PAD};
    float t0 = 0, t1 = 1; bool ok = true;
    for (int k = 0; k < 3 && ok; k++) {
      if (fabsf(d[k]) < 1e-6f) { if (o[k] < lo[k] || o[k] > hi[k]) ok = false; }
      else {
        float ta = (lo[k] - o[k]) / d[k], tb = (hi[k] - o[k]) / d[k];
        if (ta > tb) { float t = ta; ta = tb; tb = t; }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) ok = false;
      }
    }
    if (ok && t0 > 0 && t0 < tmin) tmin = t0;
  }
  return tmin;
}

static inline bool in_pond(float x, float z) { return x > COOLANT_X0 && x < COOLANT_X1 && z > COOLANT_Z0 && z < COOLANT_Z1; }
static float frand(float a, float b) { return a + (b - a) * (float)(rand() & 0xFFFF) / 65535.0f; }

/* ---------------- messages ---------------- */
void say(const char *m, float s) { strncpy(R.msg, m, sizeof R.msg - 1); R.msgT = s; }
void banner(const char *m, float s) { strncpy(R.banner, m, sizeof R.banner - 1); R.bannerT = s; }

/* ---------------- particles ---------------- */
#define MAX_PARTS 160
typedef struct { float x, y, z, vx, vy, vz, life, max; uint32_t col; float size; } Part;
static Part PARTS[MAX_PARTS];
static int partNext;
TPXParticleS16 *PARTBUF;
int PARTCOUNT;

void fx_burst(float x, float y, float z, int n, uint32_t rgba, float spd, float life) {
  for (int i = 0; i < n; i++) {
    Part *p = &PARTS[partNext]; partNext = (partNext + 1) % MAX_PARTS;
    p->x = x; p->y = y; p->z = z;
    p->vx = frand(-1, 1) * spd; p->vy = frand(.3f, 1.2f) * spd; p->vz = frand(-1, 1) * spd;
    p->life = p->max = frand(.5f, 1.0f) * life; p->col = rgba; p->size = frand(.7f, 1.0f);
  }
}

void fx_update(float dt) {
  PARTCOUNT = 0;
  for (int i = 0; i < MAX_PARTS; i++) {
    Part *p = &PARTS[i];
    if (p->life <= 0) continue;
    p->life -= dt; p->vy -= 18 * dt;
    p->x += p->vx * dt; p->y += p->vy * dt; p->z += p->vz * dt;
    if (p->life <= 0 || !PARTBUF) continue;
    int k = PARTCOUNT++;
    int16_t *pos = tpx_buffer_s16_get_pos(PARTBUF, k);
    pos[0] = (int16_t)(p->x * U); pos[1] = (int16_t)(p->y * U); pos[2] = (int16_t)(p->z * U);
    *tpx_buffer_s16_get_size(PARTBUF, k) = (int8_t)(clampf(p->life / p->max, 0.3f, 1.0f) * 62 * p->size);
    uint8_t *c = tpx_buffer_s16_get_rgba(PARTBUF, k);
    c[0] = p->col >> 24; c[1] = p->col >> 16; c[2] = p->col >> 8; c[3] = 255;
  }
  /* bolts are drawn as short particle streaks */
  for (int i = 0; i < MAX_BOLTS && PARTBUF; i++) {
    Bolt *b = &BOLTS[i];
    if (b->life <= 0) continue;
    for (int s = 0; s < 3; s++) {
      int k = PARTCOUNT++;
      int16_t *pos = tpx_buffer_s16_get_pos(PARTBUF, k);
      pos[0] = (int16_t)((b->x - b->vx * 0.012f * s) * U); pos[1] = (int16_t)(b->y * U); pos[2] = (int16_t)((b->z - b->vz * 0.012f * s) * U);
      *tpx_buffer_s16_get_size(PARTBUF, k) = 66 - s * 16;
      uint8_t *c = tpx_buffer_s16_get_rgba(PARTBUF, k);
      c[0] = s ? 0x7f : 0xd0; c[1] = s ? 0xd0 : 0xf4; c[2] = 0xff; c[3] = 255;
    }
  }
  if (PARTCOUNT & 1) { /* tpx draws pairs: pad with an invisible particle */
    int k = PARTCOUNT++;
    *tpx_buffer_s16_get_size(PARTBUF, k) = 0;
  }
}

/* ---------------- run setup ---------------- */
static const char *const GRAUL_ANIMS[] = {"Idle", "Walk", "Run", "JumpTakeoff", "JumpAir", "JumpLand", "FlailSwing", "Shoot"};
enum { GA_IDLE, GA_WALK, GA_RUN, GA_TAKEOFF, GA_AIR, GA_LAND, GA_FLAIL, GA_SHOOT };
static const char *const REDCAP_ANIMS[] = {"Idle", "Walk", "Attack", "Stunned", "KO"};
enum { RA_IDLE, RA_WALK, RA_ATTACK, RA_STUN, RA_KO };
static const char *const LESHY_ANIMS[] = {"Idle", "Walk", "Lunge", "Drop"};
enum { LA_IDLE, LA_WALK, LA_LUNGE, LA_DROP };
static const char *const JACK_ANIMS[] = {"Idle", "Hop", "Cheer", "Passenger"};
enum { JA_IDLE, JA_HOP, JA_CHEER, JA_PASSENGER };

static bool animsReady;
static void anims_init(void) {
  animator_init(&GRAUL, MODELS[MDL_GRAUL], GRAUL_ANIMS, 8);
  for (int i = 0; i < GOBLIN_COUNT; i++) animator_init(&GOB[i].an, MODELS[MDL_REDCAP], REDCAP_ANIMS, 5);
  animator_init(&LES.an, MODELS[MDL_LESHY], LESHY_ANIMS, 4);
  for (int i = 0; i < 3; i++) animator_init(&CAGES[i].an, MODELS[MDL_JACK], JACK_ANIMS, 4);
  animsReady = true;
}

void world_new_run(void) {
  if (!animsReady) { sol_init(); anims_init(); }
  memset(&R, 0, sizeof R);
  R.hp = 4; R.energy = 100; R.face = PI_F; R.camYaw = 0; R.camDist = 8.2f;
  R.liftY = LIFT_LO; R.liftDir = 1; R.liftWait = 1.5f; R.liftPowered = true;
  R.safeX = SPAWN_X; R.safeY = 0; R.safeZ = SPAWN_Z;
  R.camX = SPAWN_X; R.camY = 3.6f; R.camZ = SPAWN_Z + 8.2f;
  P = (Body){SPAWN_X, 0, SPAWN_Z, 0, 0, 0, 0.38f, 1.9f, false, -1};
  for (int i = 0; i < 3; i++) {
    CRATES[i] = (Crate){CRATE_POS[i][0], CRATE_POS[i][1], CRATE_POS[i][2], false};
    Cage *c = &CAGES[i];
    c->x = CAGE_POS[i][0]; c->y = CAGE_POS[i][1]; c->z = CAGE_POS[i][2];
    c->open = false; c->hop = 0; c->seat = -1;
    animator_play(&c->an, JA_IDLE, true, true, 1.0f + i * 0.13f);
  }
  for (int i = 0; i < GOBLIN_COUNT; i++) {
    Goblin *g = &GOB[i];
    Animator an = g->an;
    memset(g, 0, sizeof *g);
    g->an = an;
    g->b = (Body){GOBLIN_POS[i][0], 0, GOBLIN_POS[i][1], 0, 0, 0, 0.4f, 1.4f, false, -1};
    g->homeX = g->tx = GOBLIN_POS[i][0]; g->homeZ = g->tz = GOBLIN_POS[i][1];
    g->hp = 2; g->active = true; g->t = frand(0, 5); g->face = frand(-PI_F, PI_F);
    animator_play(&g->an, RA_IDLE, true, true, 1);
  }
  Animator la = LES.an;
  memset(&LES, 0, sizeof LES);
  LES.an = la;
  LES.b = (Body){LESHY_X, LESHY_Y, LESHY_Z, 0, 0, 0, 0.6f, 3.2f, false, -1};
  LES.mode = LS_WATCH; LES.hp = LESHY_HP;
  animator_play(&LES.an, LA_IDLE, true, true, 1);
  memset(BOLTS, 0, sizeof BOLTS);
  memset(PARTS, 0, sizeof PARTS);
  animator_play(&GRAUL, GA_IDLE, true, true, 1);
  grindyT = 3; grindyUp = 0;
}

/* ---------------- combat helpers ---------------- */
static void rumble(float s) { R.rumbleT = fmaxf(R.rumbleT, s); }

static void hurt(float fx, float fz) {
#ifdef TRAILER
  return;   /* trailer capture: clean takes, no knockback */
#endif
  if (R.inv > 0 || R.done || R.hp <= 0) return;
  R.hp--;
  R.dmg++; R.inv = 1.4f; R.hurtFlash = 0.35f; R.shake = 0.35f;
  sfx(SFX_HURT); rumble(0.3f);
  float a = atan2f(P.x - fx, P.z - fz);
  P.vx = sinf(a) * 9; P.vz = cosf(a) * 9; P.vy = 7; P.grounded = false; P.ground = -1;
  fx_burst(P.x, P.y + 1, P.z, 10, 0xff9a2aff, 4, 0.7f);
  if (R.hp <= 0) { sfx(SFX_KO); }
}

static void flail_hit(void) {
  float ax = sinf(R.face), az = cosf(R.face), hx = P.x + ax * 1.3f, hz = P.z + az * 1.3f;
  fx_burst(hx, P.y + 1, hz, 4, 0xb0b0c0ff, 3, 0.3f);
  for (int i = 0; i < GOBLIN_COUNT; i++) {
    Goblin *g = &GOB[i];
    if (!g->active || g->down) continue;
    if (hyp2(g->b.x - hx, g->b.z - hz) < 1.5f && fabsf(g->b.y - P.y) < 1.6f) {
      sfx_at(SFX_CLANG, g->b.x, g->b.z);
      if (g->stun > 0) g->hp = 0; else g->hp--;
      g->hurt = 0.3f;
      float a = atan2f(g->b.x - P.x, g->b.z - P.z);
      g->kx = sinf(a) * 8; g->kz = cosf(a) * 8; g->b.vy = 5;
      fx_burst(g->b.x, g->b.y + 1, g->b.z, 8, 0xffe040ff, 4, 0.4f);
      if (g->hp <= 0) {
        g->down = true; g->ko = 2.2f; R.kos++; sfx(SFX_KO); rumble(0.12f);
        animator_play(&g->an, RA_KO, true, false, 1);
      } else { g->stun = 1.2f; sfx_at(SFX_GOB, g->b.x, g->b.z); animator_play(&g->an, RA_STUN, true, true, 1); }
    }
  }
  for (int i = 0; i < 3; i++) {
    Cage *c = &CAGES[i];
    if (c->open) continue;
    if (hyp2(c->x - hx, c->z - hz) < 1.8f && fabsf(c->y - P.y) < 1.6f) {
      c->open = true; c->hop = 0.001f; c->sx = c->x; c->sy = c->y; c->sz = c->z;
      sfx(SFX_CAGE); fx_burst(c->x, c->y + 0.7f, c->z, 26, 0x8a4a2aff, 6, 0.8f); rumble(0.1f);
      animator_play(&c->an, JA_HOP, true, true, 1.2f);
    }
  }
  /* the Leshy */
  if (LES.mode >= LS_HUNT && LES.mode <= LS_STAGGER && fabsf(LES.b.y - P.y) < 2.6f && hyp2(LES.b.x - hx, LES.b.z - hz) < 1.7f) {
    bool staggered = LES.mode == LS_STAGGER;
    LES.hp -= staggered ? 2 : 1;
    sfx_at(SFX_CLANG, LES.b.x, LES.b.z); rumble(0.15f); R.shake = 0.2f;
    float a = atan2f(LES.b.x - P.x, LES.b.z - P.z);
    LES.kx = sinf(a) * (staggered ? 10 : 7); LES.kz = cosf(a) * (staggered ? 10 : 7);
    LES.flash = 0.25f;
    fx_burst(LES.b.x, LES.b.y + 2.2f, LES.b.z, 12, 0x9dff6aff, 5, 0.5f);
    if (LES.hp <= 0) {
      LES.hp = 0; LES.mode = LS_FLEE; LES.modeT = 0; R.leshyBeaten = true;
      LES.dropFx = LES.b.x; LES.dropFy = LES.b.y; LES.dropFz = LES.b.z;
      sfx(SFX_BOSSDOWN); sfx(SFX_ROAR); banner("LESHY DRIVEN OFF!", 2.4f); R.shake = 0.6f; rumble(0.5f);
      animator_play(&LES.an, LA_DROP, true, false, 0.8f);
    } else if (!staggered) { LES.slow = 0.6f; }
    else { LES.mode = LS_HUNT; LES.cd = 1.2f; }
  }
}

static void fire_bolt(void) {
  float a = R.face, bd = 16;
  int best = -1;
  for (int i = 0; i < GOBLIN_COUNT; i++) {
    Goblin *g = &GOB[i];
    if (!g->active || g->down) continue;
    float dx = g->b.x - P.x, dz = g->b.z - P.z, d = hyp2(dx, dz);
    if (d < bd && fabsf(g->b.y - P.y) < 2.2f && fabsf(angdiff(R.face, atan2f(dx, dz))) < 0.6f) { bd = d; best = i; }
  }
  if (best >= 0) a = atan2f(GOB[best].b.x - P.x, GOB[best].b.z - P.z);
  if (LES.mode >= LS_HUNT && LES.mode <= LS_STAGGER) {
    float dx = LES.b.x - P.x, dz = LES.b.z - P.z, d = hyp2(dx, dz);
    if (d < bd && fabsf(angdiff(R.face, atan2f(dx, dz))) < 0.6f) a = atan2f(dx, dz);
  }
  for (int i = 0; i < MAX_BOLTS; i++) {
    Bolt *b = &BOLTS[i];
    if (b->life > 0) continue;
    b->x = P.x + sinf(a) * 0.8f; b->y = P.y + 1.1f; b->z = P.z + cosf(a) * 0.8f;
    b->vx = sinf(a) * 28; b->vz = cosf(a) * 28; b->life = 0.7f;
    break;
  }
  R.face = a; R.shootT = 0.35f; sfx(SFX_ZAP);
  animator_play(&GRAUL, GA_SHOOT, true, false, 1.4f);
}

/* ---------------- incident (third crate) ---------------- */
static void trigger_incident(void) {
  R.incident = true; R.open = true; R.liftPowered = false; R.incidentT = 0;
  sfx(SFX_POWERDOWN); sfx(SFX_SIREN); banner("ALL 3 CRATES!", 1.8f); rumble(0.4f);
  music(MUS_CHASE);
  /* the Leshy lands far from Graul, but not between him and the door */
  static const float spots[6][2] = {{0, -14}, {-15, -12}, {15, -12}, {-14, 4}, {14, 4}, {0, 8}};
  int best = 0; float bd = -1;
  for (int i = 0; i < 6; i++) {
    float d = hyp2(spots[i][0] - P.x, spots[i][1] - P.z), toAir = hyp2(spots[i][0] - EXTRACT_X, spots[i][1] - EXTRACT_Z);
    if (d > bd && d < 26 && toAir > 9) { bd = d; best = i; }
  }
  LES.lx = spots[best][0]; LES.lz = spots[best][1];
  LES.mode = LS_DROP; LES.modeT = -0.8f; /* short beat before the leap */
  LES.dropFx = LES.b.x; LES.dropFy = LES.b.y; LES.dropFz = LES.b.z;
  for (int i = 0; i < GOBLIN_COUNT; i++) {
    Goblin *g = &GOB[i];
    if (g->active && !g->down && g->stun <= 0) { g->homeX = frand(-14, 14); g->homeZ = frand(-6, 14); }
  }
}

/* ---------------- enemies ---------------- */
static void update_goblin(Goblin *g, float dt) {
  Body *b = &g->b;
  g->t += dt; g->cd = fmaxf(0, g->cd - dt); g->hurt = fmaxf(0, g->hurt - dt);
  if (!g->active) return;
  if (g->down) {
    g->ko -= dt;
    b->vy -= GRAV * dt; move_body(b, g->kx * dt, b->vy * dt, g->kz * dt);
    g->kx *= 0.85f; g->kz *= 0.85f;
    if (g->ko <= 0) { g->active = false; fx_burst(b->x, b->y + 0.4f, b->z, 10, 0x8a6a3aff, 3, 0.7f); }
    animator_update(&g->an, dt);
    return;
  }
  float vx = 0, vz = 0, dx = P.x - b->x, dz = P.z - b->z, d = fmaxf(1e-4f, hyp2(dx, dz));
  bool chasing = false;
  if (g->stun > 0) {
    g->stun -= dt;
    if (g->stun <= 0) animator_play(&g->an, RA_IDLE, true, true, 1);
  } else if (g->retreat > 0) {
    g->retreat -= dt; vx = -dx / d * 3; vz = -dz / d * 3; g->face = atan2f(dx, dz);
  } else {
    if (d < 9 && fabsf(P.y - b->y) < 2.2f && R.hp > 0 && !R.done) {
      chasing = true;
      float sp = R.incident ? 4.8f : 4.1f;
      vx = dx / d * sp; vz = dz / d * sp; g->face = atan2f(dx, dz);
      g->barkT -= dt;
      if (g->barkT <= 0) { sfx_at(SFX_GOB, b->x, b->z); g->barkT = frand(2.5f, 4.0f); }
    } else {
      if (hyp2(g->tx - b->x, g->tz - b->z) < 0.4f || fmodf(g->t, 4.0f) < dt) {
        g->tx = g->homeX + frand(-3.5f, 3.5f); g->tz = g->homeZ + frand(-3.5f, 3.5f);
      }
      float px = g->tx - b->x, pz = g->tz - b->z, pd = fmaxf(hyp2(px, pz), 1e-3f);
      vx = px / pd * 1.6f; vz = pz / pd * 1.6f;
      g->face += angdiff(g->face, atan2f(px, pz)) * fminf(1, dt * 6);
    }
    if (d < 1.05f && fabsf(P.y - b->y) < 1.4f && g->cd <= 0 && R.inv <= 0) {
      g->cd = 1.8f; g->retreat = 1.2f; hurt(b->x, b->z);
      animator_play(&g->an, RA_ATTACK, true, false, 1.4f);
    }
  }
  if (g->kx != 0 || g->kz != 0) {
    vx += g->kx; vz += g->kz; g->kx *= 0.85f; g->kz *= 0.85f;
    if (fabsf(g->kx) < 0.1f && fabsf(g->kz) < 0.1f) g->kx = g->kz = 0;
  }
  if (in_pond(b->x + vx * dt, b->z + vz * dt) && b->y < 0.2f) vx = vz = 0;
  b->vy -= GRAV * dt;
  move_body(b, vx * dt, b->vy * dt, vz * dt);
  b->x = clampf(b->x, -20, 20); b->z = clampf(b->z, -20, 20);
  if (b->y < -1.2f) { b->x = g->homeX; b->y = 0; b->z = g->homeZ; b->vy = 0; }
  float sp = hyp2(vx, vz);
  if (g->stun > 0) animator_play(&g->an, RA_STUN, false, true, 1);
  else if (g->an.cur == RA_ATTACK && !animator_done(&g->an)) {}
  else if (sp > 0.3f) animator_play(&g->an, RA_WALK, false, true, fmaxf(0.7f, sp / 2.6f));
  else animator_play(&g->an, RA_IDLE, false, true, 1);
  (void)chasing;
  animator_update(&g->an, dt);
}

static void update_leshy(float dt) {
  Leshy *L = &LES; Body *b = &L->b;
  L->t += dt; L->modeT += dt; L->flash = fmaxf(0, L->flash - dt);
  switch (L->mode) {
  case LS_WATCH:
    L->face = atan2f(P.x - b->x, P.z - b->z);
    break;
  case LS_DROP: {
    if (L->modeT < 0) { L->face = atan2f(P.x - b->x, P.z - b->z); break; }
    if (L->an.cur != LA_DROP) { animator_play(&L->an, LA_DROP, true, false, 0.55f); sfx(SFX_ROAR); }
    float k = fminf(1, L->modeT / 1.3f);
    b->x = lerpf(L->dropFx, L->lx, k); b->z = lerpf(L->dropFz, L->lz, k);
    b->y = lerpf(L->dropFy, 0, k) + sinf(k * PI_F) * 4;
    L->face = atan2f(P.x - b->x, P.z - b->z);
    if (k >= 1) {
      L->mode = LS_HUNT; L->modeT = 0; b->y = 0; b->vy = 0;
      fx_burst(b->x, 0.4f, b->z, 30, 0x20242cff, 7, 1.0f);
      sfx(SFX_LAND); R.shake = 0.6f; rumble(0.35f);
      say("It came down off the gantry. MOVE!", 2.6f);
      animator_play(&L->an, LA_WALK, true, true, 1.5f);
    }
    break;
  }
  case LS_HUNT: case LS_WINDUP: case LS_LUNGE: case LS_STAGGER: {
    L->cd = fmaxf(0, L->cd - dt); L->slow = fmaxf(0, L->slow - dt);
    float dx = P.x - b->x, dz = P.z - b->z, d = fmaxf(hyp2(dx, dz), 1e-3f), vx = 0, vz = 0;
    bool above = P.y - b->y > 2;
    float rage = L->hp <= 2 ? 1.2f : 1.0f;
    if (L->mode == LS_HUNT) {
      float sp = (L->slow > 0 ? 1.6f : (above ? 1.5f : 4.6f)) * rage;
      if (R.done || R.hp <= 0) sp = 0;
      vx = dx / d * sp; vz = dz / d * sp;
      L->face += angdiff(L->face, atan2f(dx, dz)) * fminf(1, dt * 8);
      if (d < 4.6f && !above && L->cd <= 0 && R.hp > 0 && !R.done) {
        L->mode = LS_WINDUP; L->modeT = 0; sfx_at(SFX_GOB2, b->x, b->z);
        animator_play(&L->an, LA_IDLE, true, true, 2.0f);
      }
      if (L->an.cur != LA_LUNGE || animator_done(&L->an)) animator_play(&L->an, LA_WALK, false, true, L->slow > 0 ? 0.5f : 1.5f * rage);
      if (d < 1.3f && fabsf(P.y - b->y) < 2 && L->cd <= 0) { L->cd = 1.2f; hurt(b->x, b->z); animator_play(&L->an, LA_LUNGE, true, false, 1.4f); }
    } else if (L->mode == LS_WINDUP) {
      L->face += angdiff(L->face, atan2f(dx, dz)) * fminf(1, dt * 10);
      L->flash = 0.1f;
      if (L->modeT > 0.55f / rage) {
        L->mode = LS_LUNGE; L->modeT = 0; sfx_at(SFX_ROAR, b->x, b->z);
        animator_play(&L->an, LA_LUNGE, true, false, 1.6f);
      }
    } else if (L->mode == LS_LUNGE) {
      vx = sinf(L->face) * 12; vz = cosf(L->face) * 12;
      if (d < 1.5f && fabsf(P.y - b->y) < 2) hurt(b->x, b->z);
      if (L->modeT > 0.38f) { L->mode = LS_HUNT; L->modeT = 0; L->cd = 1.6f; }
    } else { /* stagger */
      if (L->modeT > 1.4f) { L->mode = LS_HUNT; L->modeT = 0; L->cd = 0.8f; }
    }
    if (L->kx != 0 || L->kz != 0) {
      vx += L->kx; vz += L->kz; L->kx *= 0.85f; L->kz *= 0.85f;
      if (fabsf(L->kx) < 0.1f && fabsf(L->kz) < 0.1f) L->kx = L->kz = 0;
    }
    /* steer round the coolant pool instead of stalling at its edge */
    if (in_pond(b->x + vx * 0.5f, b->z + vz * 0.5f)) {
      float base = atan2f(vx, vz), spd = hyp2(vx, vz), bestA = 0; bool found = false; float bd = 1e9f;
      static const float offs[6] = {1, -1, 1.6f, -1.6f, 2.2f, -2.2f};
      for (int i = 0; i < 6; i++) {
        float a = base + offs[i], nx = b->x + sinf(a) * spd * 0.5f, nz = b->z + cosf(a) * spd * 0.5f;
        if (in_pond(nx, nz)) continue;
        float dd = hyp2(P.x - nx, P.z - nz);
        if (dd < bd) { bd = dd; bestA = a; found = true; }
      }
      if (!found) vx = vz = 0; else { vx = sinf(bestA) * spd; vz = cosf(bestA) * spd; }
    }
    b->vy -= GRAV * dt;
    move_body(b, vx * dt, b->vy * dt, vz * dt);
    b->x = clampf(b->x, -19.5f, 19.5f); b->z = clampf(b->z, -19.5f, 19.5f);
    if (b->y < -1.0f) { b->x = L->lx; b->y = 0; b->z = L->lz; b->vy = 0; }
    break;
  }
  case LS_FLEE: {
    float k = fminf(1, L->modeT / 1.6f);
    b->x = lerpf(L->dropFx, LESHY_X, k); b->z = lerpf(L->dropFz, LESHY_Z - 3, k);
    b->y = lerpf(L->dropFy, LESHY_Y + 2, k) + sinf(k * PI_F) * 5;
    L->face = atan2f(LESHY_X - L->dropFx, LESHY_Z - L->dropFz) + PI_F;
    if (k >= 1) L->mode = LS_GONE;
    break;
  }
  case LS_GONE: break;
  }
  animator_update(&L->an, dt);
}

static void update_cages(float dt) {
  int riders = 0;
  for (int i = 0; i < 3; i++) if (CAGES[i].open && CAGES[i].hop < 0) riders++;
  for (int i = 0; i < 3; i++) {
    Cage *c = &CAGES[i];
    if (c->open && c->hop > 0) {
      c->hop += dt;
      if (c->hop >= 0.7f) {
        c->hop = -1; c->seat = riders++; R.critters++;
        sfx(SFX_CRITTER); banner("CRITTER FREED!", 1.6f);
        animator_play(&c->an, JA_PASSENGER, true, true, 1);
      }
    }
    animator_update(&c->an, dt);
  }
}

static void update_grindylow(float dt) {
  /* cosmetic lurker: surfaces at a random gap in the coolant, eyes on Graul, then sinks */
  grindyT -= dt;
  static int phase = 0;
  static const float spots[5][2] = {{-3.3f, 3.8f}, {3.4f, 3.2f}, {-1.6f, -2.2f}, {1.8f, 0.2f}, {3.6f, 4.6f}};
  if (phase == 0 && grindyT <= 0) { int s = rand() % 5; grindyX = spots[s][0]; grindyZ = spots[s][1]; phase = 1; grindyT = 3.4f; }
  else if (phase == 1) { grindyUp = fminf(1, grindyUp + dt * 1.5f); if (grindyT <= 0) phase = 2; }
  else if (phase == 2) { grindyUp = fmaxf(0, grindyUp - dt * 1.2f); if (grindyUp <= 0) { phase = 0; grindyT = frand(4, 8); } }
}

/* ---------------- camera ---------------- */
static void update_camera(float dt) {
  float D = R.camDist, H = 3.6f * (R.camDist / 8.2f);
  float px = P.x, py = P.y + 1.3f, pz = P.z;
  float tx = P.x + sinf(R.camYaw) * D, tz = P.z + cosf(R.camYaw) * D, ty = P.y + H;
  tx = clampf(tx, -20, 20); tz = clampf(tz, -20, 20.2f); ty = clampf(ty, 1.2f, 14);
  float t = seg_hit(px, py, pz, tx, ty, tz);
  bool pulled = false;
  /* Something solid between Graul and the lens: before pulling the boom in to a close-up,
     try craning up over the obstacle (stacked crates, deck walls, pump housings). */
  if (t < 0.6f) {
    static const float lifts[2] = {2.4f, 4.8f};
    for (int i = 0; i < 2; i++) {
      float cx = px + (tx - px) * 0.85f, cz = pz + (tz - pz) * 0.85f, cy = fminf(ty + lifts[i], 14.5f);
      float c = seg_hit(px, py, pz, cx, cy, cz);
      if (c >= 0.95f) { tx = cx; ty = cy; tz = cz; t = 1; break; }
      if (c > t + 0.2f) { tx = cx; ty = cy; tz = cz; t = c; }
    }
  }
  if (t < 1) { float f = fmaxf(0.12f, t - 0.06f); tx = px + (tx - px) * f; ty = py + (ty - py) * f; tz = pz + (tz - pz) * f; pulled = true; }
  /* Never let the camera sit inside Graul: when the boom is short (wall clamp, pull-in,
     or Graul running straight at the lens), lift it so it looks down over his head. */
  float hd = hyp2(tx - px, tz - pz);
  if (hd < 2.4f) { float lift = (2.4f - hd) * 1.1f; ty = fminf(ty + lift, 14.5f); }
  float cur = sqrtf((R.camX - px) * (R.camX - px) + (R.camY - py) * (R.camY - py) + (R.camZ - pz) * (R.camZ - pz));
  float want = sqrtf((tx - px) * (tx - px) + (ty - py) * (ty - py) + (tz - pz) * (tz - pz));
  float k = 1 - expf(-dt * (pulled && want < cur ? 28 : 7));
  R.camX += (tx - R.camX) * k; R.camY += (ty - R.camY) * k; R.camZ += (tz - R.camZ) * k;
  /* hard floor on the actual (smoothed) camera: push it out along the boom if he outran it */
  float ddx = R.camX - px, ddy = R.camY - py, ddz = R.camZ - pz, dd = sqrtf(ddx * ddx + ddy * ddy + ddz * ddz);
  if (dd < 1.9f) {
    if (dd < 0.01f) { ddx = 0; ddy = 1; ddz = 0; dd = 1; }
    float s = 1.9f / dd;
    float nx = px + ddx * s, ny = py + ddy * s + 0.3f, nz = pz + ddz * s;
    if (seg_hit(px, py, pz, nx, ny, nz) >= 1) { R.camX = nx; R.camY = ny; R.camZ = nz; }
  }
}

/* ---------------- main update ---------------- */
void world_update(float dt) {
  R.t += dt; R.inv = fmaxf(0, R.inv - dt);
  R.msgT -= dt; R.bannerT -= dt; R.hurtFlash = fmaxf(0, R.hurtFlash - dt); R.shake = fmaxf(0, R.shake - dt);
  R.landT = fmaxf(0, R.landT - dt);
  if (R.rumbleT > 0) {
    R.rumbleT -= dt;
    joypad_set_rumble_active(JOYPAD_PORT_1, R.rumbleT > 0);
  }

  /* lift */
  float prevLY = R.liftY;
  if (R.liftPowered) {
    if (R.liftWait > 0) R.liftWait -= dt;
    else {
      R.liftY += R.liftDir * LIFT_SPEED * dt;
      if (R.liftY >= LIFT_HI) { R.liftY = LIFT_HI; R.liftDir = -1; R.liftWait = LIFT_DWELL; }
      if (R.liftY <= LIFT_LO) { R.liftY = LIFT_LO; R.liftDir = 1; R.liftWait = LIFT_DWELL; }
    }
  }
  SOL[LIFT_IDX].y0 = R.liftY - LIFT_TH; SOL[LIFT_IDX].y1 = R.liftY;
  if (P.ground == LIFT_IDX) P.y += R.liftY - prevLY;

  bool alive = R.hp > 0 && !R.done;

  /* input -> movement */
  float ix = alive ? IN.sx : 0, iy = alive ? -IN.sy : 0;
  float il = hyp2(ix, iy);
  float ci = 0;
  if (IN.cl) ci += 1;
  if (IN.cr) ci -= 1;
  if (ci != 0) { R.camYaw += ci * 2.4f * dt; R.camManual = 1.5f; }
  if (IN.pcu) R.camDist = R.camDist > 7 ? 5.6f : 8.2f;  /* C-up/down: near and far camera */
  if (IN.pcd) R.camDist = R.camDist < 9 ? 10.5f : 8.2f;
  if ((IN.pr || IN.pl) && alive) { R.camYaw = R.face + PI_F; R.camManual = 1.5f; }
  R.camManual = fmaxf(0, R.camManual - dt);
  float fx = -sinf(R.camYaw), fz = -cosf(R.camYaw), rx = -fz, rz = fx;
  float mx = rx * ix + fx * (-iy), mz = rz * ix + fz * (-iy);
  float acc = P.grounded ? 42 : 16, tvx = mx * RUN_SPEED, tvz = mz * RUN_SPEED;
  P.vx += clampf(tvx - P.vx, -acc * dt, acc * dt);
  P.vz += clampf(tvz - P.vz, -acc * dt, acc * dt);
  if (il > 0.15f) R.face += angdiff(R.face, atan2f(mx, mz)) * fminf(1, dt * 14);
  if (R.camManual <= 0 && il > 0.3f) {
    float want = atan2f(-mx, -mz), d = angdiff(R.camYaw, want);
    if (fabsf(d) < 2.3f) R.camYaw += d * dt * 0.9f;
  }

  /* jump: coyote time + buffered press + variable height */
  R.coyote = P.grounded ? 0.12f : R.coyote - dt;
  if (IN.pa && alive) R.buffer = 0.14f; else R.buffer -= dt;
  if (R.buffer > 0 && R.coyote > 0) {
    P.vy = JUMP_V; R.buffer = 0; R.coyote = 0; P.grounded = false; P.ground = -1; sfx(SFX_JUMP);
    animator_play(&GRAUL, GA_TAKEOFF, true, false, 1.2f);
  }
  if (!IN.holdA && P.vy > 0) P.vy -= GRAV * 1.3f * dt;
  P.vy -= GRAV * dt;
  if (P.vy < -24) P.vy = -24;
  float fallV = P.vy;
  bool landed = move_body(&P, P.vx * dt, P.vy * dt, P.vz * dt);
  if (landed && fallV <= 0) {
    sfx(SFX_LAND); R.landT = 0.2f;
    if (fallV < -14) { fx_burst(P.x, P.y + 0.1f, P.z, 6, 0x8890a0ff, 2.5f, 0.4f); }
  }
  if (P.grounded && P.ground >= 0 && P.ground != LIFT_IDX && SOL[P.ground].y1 > -0.5f) {
    AABB *q = &SOL[P.ground]; float m = 0.5f;
    R.safeX = q->x1 - q->x0 > 2 * m ? clampf(P.x, q->x0 + m, q->x1 - m) : (q->x0 + q->x1) / 2;
    R.safeY = P.y;
    R.safeZ = q->z1 - q->z0 > 2 * m ? clampf(P.z, q->z0 + m, q->z1 - m) : (q->z0 + q->z1) / 2;
  }
  /* coolant */
  if (P.y < -1.2f) {
    sfx(SFX_SPLASH); fx_burst(P.x, -0.6f, P.z, 16, 0x46b050ff, 6, 0.8f);
    R.dunk++;
    P.x = R.safeX; P.y = R.safeY; P.z = R.safeZ; P.vx = P.vz = P.vy = 0; R.inv = 0;
    hurt(P.x, P.z - 1); P.vx = P.vz = 0; P.vy = 0;
    if (R.hp > 0) say("Coolant. Something brushed your leg.", 2.6f);
  }
  P.x = clampf(P.x, -20.2f, 20.2f); P.z = clampf(P.z, -20.2f, 20.2f);

  /* footsteps */
  float spd = hyp2(P.vx, P.vz);
  if (P.grounded && spd > 1.5f) {
    R.stepT -= dt * spd / 3.4f;
    if (R.stepT <= 0) { sfx(SFX_STEP); R.stepT = 0.5f; }
  }

  /* energy */
  R.eDelay -= dt;
  if (R.eDelay <= 0) R.energy = fminf(100, R.energy + 18 * dt);

  /* attacks */
  if (IN.pb && alive && R.att <= 0) {
    R.att = 0.42f; R.attHit = false; sfx(SFX_FLAIL);
    animator_play(&GRAUL, GA_FLAIL, true, false, 1.6f);
  }
  if (R.att > 0) {
    R.att -= dt;
    if (!R.attHit && 1 - R.att / 0.42f > 0.3f) { R.attHit = true; flail_hit(); }
  }
  if (IN.pz && alive) {
    if (R.energy >= 25) { R.energy -= 25; R.eDelay = 0.7f; fire_bolt(); }
    else sfx(SFX_UIBACK);
  }
  R.shootT = fmaxf(0, R.shootT - dt);

  /* bolts */
  for (int i = 0; i < MAX_BOLTS; i++) {
    Bolt *b = &BOLTS[i];
    if (b->life <= 0) continue;
    b->x += b->vx * dt; b->z += b->vz * dt; b->life -= dt;
    for (int k = 0; k < LEVEL_SOLID_COUNT && b->life > 0; k++) {
      const AABB *s = &SOL[k];
      if (b->x > s->x0 && b->x < s->x1 && b->y > s->y0 && b->y < s->y1 && b->z > s->z0 && b->z < s->z1) {
        b->life = 0; fx_burst(b->x, b->y, b->z, 4, 0x7fd0ffff, 2, 0.3f);
      }
    }
    for (int k = 0; k < GOBLIN_COUNT && b->life > 0; k++) {
      Goblin *g = &GOB[k];
      if (!g->active || g->down) continue;
      if (hyp2(b->x - g->b.x, b->z - g->b.z) < 0.7f && b->y > g->b.y && b->y < g->b.y + 1.7f) {
        b->life = 0; g->stun = 3.2f; sfx_at(SFX_STUN, g->b.x, g->b.z);
        fx_burst(b->x, b->y, b->z, 8, 0x7fd0ffff, 4, 0.4f);
        animator_play(&g->an, RA_STUN, true, true, 1);
      }
    }
    if (b->life > 0 && LES.mode >= LS_HUNT && LES.mode <= LS_STAGGER &&
        b->y > LES.b.y && b->y < LES.b.y + 3.4f && hyp2(b->x - LES.b.x, b->z - LES.b.z) < 0.9f) {
      b->life = 0; fx_burst(b->x, b->y, b->z, 8, 0x7fd0ffff, 3, 0.5f);
      if (LES.mode != LS_STAGGER) { LES.mode = LS_STAGGER; LES.modeT = 0; sfx_at(SFX_STUN, LES.b.x, LES.b.z); animator_play(&LES.an, LA_IDLE, true, true, 0.4f); }
      else LES.modeT = fminf(LES.modeT, 0.6f);
    }
  }

  /* crates */
  for (int i = 0; i < 3; i++) {
    Crate *c = &CRATES[i];
    if (c->got) continue;
    float cy = c->y + 0.6f + sinf(R.t * 3 + c->x) * 0.12f;
    float dx = c->x - P.x, dy = cy - (P.y + 0.9f), dz = c->z - P.z;
    if (sqrtf(dx * dx + dy * dy + dz * dz) < 1.35f && alive) {
      c->got = true; R.order[R.crates] = i; R.crates++;
      sfx(SFX_CRATE); fx_burst(c->x, cy, c->z, 24, 0xffc93aff, 6, 0.9f); rumble(0.1f);
      if (R.crates < 3) { char m[24]; snprintf(m, sizeof m, "GOLD CRATE %d/3", R.crates); banner(m, 1.8f); }
      else trigger_incident();
    }
  }

  update_cages(dt);
  for (int i = 0; i < GOBLIN_COUNT; i++) update_goblin(&GOB[i], dt);
  update_leshy(dt);
  update_grindylow(dt);

  if (R.incident) {
    R.incidentT += dt;
    if (R.incidentT - dt < 1.7f && R.incidentT >= 1.7f && R.hp > 0) say("Power's gone. The airlock's open. GET OUT!", 3.6f);
  }
  if (R.open) R.doorT += dt;

  /* extraction */
  if (R.open && !R.done && R.hp > 0 && hyp2(P.x - EXTRACT_X, P.z - EXTRACT_Z) < 1.9f && P.y < 1.5f) {
    R.done = true; R.extractT = 0; sfx(SFX_OPEN);
    joypad_set_rumble_active(JOYPAD_PORT_1, false);
  }
  if (R.done) R.extractT += dt;

  /* Graul animation state */
  if (R.att > 0 || (GRAUL.cur == GA_FLAIL && !animator_done(&GRAUL))) {}
  else if (R.shootT > 0) {}
  else if (!P.grounded) {
    if (GRAUL.cur == GA_TAKEOFF && !animator_done(&GRAUL)) {}
    else animator_play(&GRAUL, GA_AIR, false, true, 1);
  } else if (R.landT > 0.05f && spd < 2 && (GRAUL.cur == GA_AIR || GRAUL.cur == GA_TAKEOFF)) {
    animator_play(&GRAUL, GA_LAND, true, false, 1.3f);
  } else if (GRAUL.cur == GA_LAND && !animator_done(&GRAUL)) {}
  else if (spd > 4.6f) animator_play(&GRAUL, GA_RUN, false, true, spd / 6.5f);
  else if (spd > 0.4f) animator_play(&GRAUL, GA_WALK, false, true, fmaxf(0.6f, spd / 3.2f));
  else animator_play(&GRAUL, GA_IDLE, false, true, 1);
  animator_update(&GRAUL, dt);

  update_camera(dt);
  fx_update(dt);
}
