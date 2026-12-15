// Sneaky Kryptid 64 — v0.1 prototype
// 3D rail-shooter remake of Sneaky Kryptid: Kryptids in Space.
// libdragon (preview) + Tiny3D. All art is procedural placeholder geometry.
#include <libdragon.h>
#include <t3d/t3d.h>
#include <t3d/t3dmath.h>
#include <math.h>
#include "mesh.h"

#define FB_COUNT 3
#define MAT_PER_FRAME 200
#define FONT_DBG 1

#define SCR_W 320
#define SCR_H 240

// ---- tuning -----------------------------------------------------------------
#define FIELD_X 70.0f
#define FIELD_Y_MIN -40.0f
#define FIELD_Y_MAX 45.0f
#define SCROLL_SPEED 6.0f
#define SHOT_SPEED 16.0f
#define WAVE_TIME (60 * 50)   // frames of saucer waves before the boss
#define BOSS_Z -200.0f

#define MAX_SHOTS 24
#define MAX_ENEMIES 12
#define MAX_ORBS 40
#define MAX_SHARDS 40
#define NUM_RINGS 7
#define NUM_STARS 70

typedef enum { ST_TITLE, ST_PLAY, ST_WARNING, ST_BOSS, ST_WIN, ST_GAMEOVER } state_t;
typedef enum { MODE_CADET = 0, MODE_HUNTER = 1 } gamemode_t;

typedef struct { bool on; float x, y, z; } shot_t;
typedef struct {
  bool on; bool elite;
  float x, y, z, tx, ty, tz;   // position and hover target
  int hp, timer, fireTimer, phase;
  float spin;
} enemy_t;
typedef struct { bool on; bool big; int hp; float x, y, z, vx, vy, vz, r; } orb_t;
typedef struct { bool on; float x, y, z, vx, vy, vz, rx, ry, life; } shard_t;
typedef struct { float x, y, z; } star_t;

static struct {
  state_t state;
  gamemode_t mode;
  int frame, stateTimer;
  // player
  float px, py, vx, vy;
  float roll, rollTimer, rollCooldown;
  int hearts, maxHearts, invuln, fireCd;
  long bounty;
  // world
  float ringZ[NUM_RINGS];
  star_t stars[NUM_STARS];
  shot_t shots[MAX_SHOTS];
  enemy_t enemies[MAX_ENEMIES];
  orb_t orbs[MAX_ORBS];
  shard_t shards[MAX_SHARDS];
  int waveTimer, spawnTimer, waveCount;
  // boss
  float bx, by, bz;
  int bossHp, bossMaxHp, bossAtk, bossAtkCount, bossFlash;
  bool paused;
} G;

// ---- render helpers -----------------------------------------------------------
static T3DMat4FP *matPool;
static int matUsed, frameIdx;
static T3DViewport viewport;

static float frandf(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }

static void draw_mesh(const skmesh_t *m, float scale, float rx, float ry, float rz, float x, float y, float z) {
  if (matUsed >= MAT_PER_FRAME) return;
  T3DMat4FP *mat = &matPool[frameIdx * MAT_PER_FRAME + matUsed++];
  t3d_mat4fp_from_srt_euler(mat, (float[3]){scale, scale, scale}, (float[3]){rx, ry, rz}, (float[3]){x, y, z});
  t3d_matrix_push(mat);
  mesh_draw(m);
  t3d_matrix_pop(1);
}

static void fill_rect(int x0, int y0, int x1, int y1, color_t c) {
  rdpq_set_mode_fill(c);
  rdpq_fill_rectangle(x0, y0, x1, y1);
}

// ---- spawning -------------------------------------------------------------------
static void spawn_shards(float x, float y, float z, int n, float speed) {
  for (int i = 0; i < MAX_SHARDS && n > 0; i++) {
    shard_t *s = &G.shards[i];
    if (s->on) continue;
    s->on = true; s->x = x; s->y = y; s->z = z;
    s->vx = frandf(-1, 1) * speed; s->vy = frandf(-1, 1) * speed; s->vz = frandf(-0.5f, 1.2f) * speed;
    s->rx = frandf(0, 6); s->ry = frandf(0, 6); s->life = frandf(25, 45);
    n--;
  }
}

static void spawn_orb(float x, float y, float z, float tx, float ty, float tz, float speed, bool big) {
  for (int i = 0; i < MAX_ORBS; i++) {
    orb_t *o = &G.orbs[i];
    if (o->on) continue;
    float dx = tx - x, dy = ty - y, dz = tz - z;
    float l = sqrtf(dx * dx + dy * dy + dz * dz);
    if (l < 1) l = 1;
    o->on = true; o->big = big; o->hp = big ? 3 : 1;
    o->x = x; o->y = y; o->z = z;
    o->vx = dx / l * speed; o->vy = dy / l * speed; o->vz = dz / l * speed;
    o->r = big ? 2.0f : 1.0f;   // grows as it approaches
    return;
  }
}

static void spawn_wave(void) {
  G.waveCount++;
  bool elite = (G.waveCount % 4) == 0;
  int n = elite ? 2 : 3;
  int pattern = G.waveCount % 3;
  for (int k = 0; k < n; k++) {
    for (int i = 0; i < MAX_ENEMIES; i++) {
      enemy_t *e = &G.enemies[i];
      if (e->on) continue;
      e->on = true; e->elite = elite;
      e->hp = elite ? 5 : 2;
      e->phase = 0; e->timer = 0; e->spin = frandf(0, 6);
      e->x = frandf(-150, 150); e->y = frandf(40, 90); e->z = -700 - k * 40;
      float spread = (n == 3) ? (k - 1) * 40.0f : (k == 0 ? -30.0f : 30.0f);
      if (pattern == 0)      { e->tx = spread;          e->ty = 15; }
      else if (pattern == 1) { e->tx = spread * 0.8f;   e->ty = -15 + k * 15; }
      else                   { e->tx = spread * 1.2f;   e->ty = 25 - (k == 1) * 20; }
      e->tz = -110 - k * 12;
      e->fireTimer = 40 + k * 25 + rand() % 40;
      break;
    }
  }
}

// ---- state changes ------------------------------------------------------------------
static void reset_run(void) {
  gamemode_t mode = G.mode;
  star_t stars[NUM_STARS];
  memcpy(stars, G.stars, sizeof(stars));
  memset(&G, 0, sizeof(G));
  memcpy(G.stars, stars, sizeof(stars));
  G.mode = mode;
  G.maxHearts = (mode == MODE_CADET) ? 6 : 3;
  G.hearts = G.maxHearts;
  for (int i = 0; i < NUM_RINGS; i++) G.ringZ[i] = -i * 110.0f;
  G.spawnTimer = 60;
}

static void set_state(state_t s) { G.state = s; G.stateTimer = 0; }

static void hurt_player(void) {
  if (G.invuln > 0 || G.rollTimer > 0) return;
  G.hearts--;
  G.invuln = 90;
  spawn_shards(G.px, G.py, 0, 8, 1.2f);
  if (G.hearts <= 0) {
    spawn_shards(G.px, G.py, 0, 20, 2.0f);
    set_state(ST_GAMEOVER);
  }
}

// ---- update ---------------------------------------------------------------------------
static void update_player(joypad_inputs_t in, joypad_buttons_t held, joypad_buttons_t pressed) {
  float sx = in.stick_x, sy = in.stick_y;
  if (fabsf(sx) < 8) sx = 0;
  if (fabsf(sy) < 8) sy = 0;
  // D-pad works too.
  if (held.d_left) sx = -80; if (held.d_right) sx = 80;
  if (held.d_up) sy = 80;    if (held.d_down) sy = -80;

  float maxV = 2.4f;
  G.vx += (sx / 80.0f * maxV - G.vx) * 0.18f;
  G.vy += (sy / 80.0f * maxV - G.vy) * 0.18f;
  G.px += G.vx; G.py += G.vy;
  if (G.px < -FIELD_X) { G.px = -FIELD_X; G.vx = 0; }
  if (G.px >  FIELD_X) { G.px =  FIELD_X; G.vx = 0; }
  if (G.py < FIELD_Y_MIN) { G.py = FIELD_Y_MIN; G.vy = 0; }
  if (G.py > FIELD_Y_MAX) { G.py = FIELD_Y_MAX; G.vy = 0; }

  // Barrel roll (B, Z or R): brief invulnerability, deflects orbs.
  if (G.rollCooldown > 0) G.rollCooldown--;
  if ((pressed.b || pressed.z || pressed.r) && G.rollTimer <= 0 && G.rollCooldown <= 0) {
    G.rollTimer = 28; G.rollCooldown = 50;
  }
  if (G.rollTimer > 0) { G.rollTimer--; G.roll += 6.2831853f / 28.0f; }
  else G.roll = 0;

  // Autofire while A is held: twin wing lasers.
  if (G.fireCd > 0) G.fireCd--;
  if (held.a && G.fireCd <= 0) {
    G.fireCd = 6;
    int fired = 0;
    for (int i = 0; i < MAX_SHOTS && fired < 2; i++) {
      if (G.shots[i].on) continue;
      G.shots[i] = (shot_t){true, G.px + (fired ? 9.0f : -9.0f), G.py - 1.0f, -8.0f};
      fired++;
    }
  }
  if (G.invuln > 0) G.invuln--;
}

static bool hit_sphere(float ax, float ay, float az, float bx, float by, float bz, float r) {
  float dx = ax - bx, dy = ay - by, dz = az - bz;
  return dx * dx + dy * dy + dz * dz < r * r;
}

static void update_shots(void) {
  for (int i = 0; i < MAX_SHOTS; i++) {
    shot_t *s = &G.shots[i];
    if (!s->on) continue;
    // Sub-step so fast bolts don't tunnel through targets.
    for (int step = 0; step < 2 && s->on; step++) {
      s->z -= SHOT_SPEED / 2;
      if (s->z < -800) { s->on = false; break; }
      for (int k = 0; k < MAX_ENEMIES; k++) {
        enemy_t *e = &G.enemies[k];
        if (!e->on || !hit_sphere(s->x, s->y, s->z, e->x, e->y, e->z, 16)) continue;
        s->on = false;
        spawn_shards(s->x, s->y, s->z, 2, 0.8f);
        if (--e->hp <= 0) {
          e->on = false;
          G.bounty += e->elite ? 600 : 250;
          spawn_shards(e->x, e->y, e->z, 10, 1.8f);
        }
        break;
      }
      if (!s->on) break;
      for (int k = 0; k < MAX_ORBS; k++) {
        orb_t *o = &G.orbs[k];
        if (!o->on || !hit_sphere(s->x, s->y, s->z, o->x, o->y, o->z, o->r * 1.6f + 3)) continue;
        s->on = false;
        if (--o->hp <= 0) { o->on = false; G.bounty += 50; spawn_shards(o->x, o->y, o->z, 3, 1.0f); }
        break;
      }
      if (!s->on) break;
      if (G.state == ST_BOSS && G.bossHp > 0 && hit_sphere(s->x, s->y, s->z, G.bx, G.by + 22, G.bz, 44)) {
        s->on = false;
        G.bossHp--; G.bossFlash = 4;
        spawn_shards(s->x, s->y, s->z, 2, 1.0f);
        if (G.bossHp <= 0) {
          G.bounty += 26000;
          spawn_shards(G.bx, G.by, G.bz, 30, 3.0f);
          set_state(ST_WIN);
        }
      }
    }
  }
}

static void update_enemies(void) {
  float orbSpeed = (G.mode == MODE_CADET) ? 2.6f : 3.6f;
  for (int i = 0; i < MAX_ENEMIES; i++) {
    enemy_t *e = &G.enemies[i];
    if (!e->on) continue;
    e->timer++; e->spin += 0.08f;
    if (e->phase == 0) {             // fly in
      e->x += (e->tx - e->x) * 0.04f;
      e->y += (e->ty - e->y) * 0.04f;
      e->z += (e->tz - e->z) * 0.05f;
      if (fabsf(e->z - e->tz) < 6) { e->phase = 1; e->timer = 0; }
    } else if (e->phase == 1) {      // hover and fire
      e->x = e->tx + sinf(e->timer * 0.03f + i) * 10;
      e->y = e->ty + sinf(e->timer * 0.05f + i * 2) * 5;
      if (--e->fireTimer <= 0) {
        int cadetSlow = (G.mode == MODE_CADET) ? 60 : 0;
        e->fireTimer = 90 + cadetSlow + rand() % 60;
        if (e->elite) {
          spawn_orb(e->x - 5, e->y, e->z + 8, G.px - 10, G.py, 0, orbSpeed, false);
          spawn_orb(e->x + 5, e->y, e->z + 8, G.px + 10, G.py, 0, orbSpeed, false);
        } else {
          spawn_orb(e->x, e->y, e->z + 8, G.px, G.py, 0, orbSpeed, false);
        }
      }
      if (e->timer > 60 * 7) e->phase = 2;
    } else {                          // leave
      e->y += 2.0f; e->z -= 4.0f;
      if (e->y > 160) e->on = false;
    }
  }
}

static void update_orbs(void) {
  for (int i = 0; i < MAX_ORBS; i++) {
    orb_t *o = &G.orbs[i];
    if (!o->on) continue;
    o->x += o->vx; o->y += o->vy; o->z += o->vz;
    float maxR = o->big ? 4.5f : 2.6f;
    if (o->r < maxR) o->r += 0.02f;
    if (o->z > 60) { o->on = false; continue; }
    if (fabsf(o->z) < 8 && hit_sphere(o->x, o->y, o->z, G.px, G.py, 0, o->r + 4.5f)) {
      if (G.rollTimer > 0) {           // barrel roll knocks orbs away
        o->vx = -o->vx * 2; o->vy = 3; o->vz = -6;
        G.bounty += 25;
      } else if (G.invuln <= 0) {
        o->on = false;
        hurt_player();
      }
    }
  }
}

static void update_world(void) {
  for (int i = 0; i < NUM_RINGS; i++) {
    G.ringZ[i] += SCROLL_SPEED;
    if (G.ringZ[i] > 80) G.ringZ[i] -= NUM_RINGS * 110.0f;
  }
  for (int i = 0; i < NUM_STARS; i++) {
    star_t *s = &G.stars[i];
    s->z += SCROLL_SPEED * 1.6f;
    if (s->z > 70) { s->x = frandf(-400, 400); s->y = frandf(-300, 300); s->z = -900; }
  }
  for (int i = 0; i < MAX_SHARDS; i++) {
    shard_t *s = &G.shards[i];
    if (!s->on) continue;
    s->x += s->vx; s->y += s->vy; s->z += s->vz + SCROLL_SPEED * 0.3f;
    s->rx += 0.2f; s->ry += 0.15f;
    if (--s->life <= 0) s->on = false;
  }
}

static void update_boss(void) {
  G.stateTimer++;
  float t = G.stateTimer;
  float targetZ = BOSS_Z;
  G.bz += (targetZ - G.bz) * 0.02f;
  G.bx = sinf(t * 0.012f) * 45;
  G.by = 8 + sinf(t * 0.017f) * 18;
  if (G.bossFlash > 0) G.bossFlash--;
  if (G.stateTimer < 120) return; // entrance

  bool angry = G.bossHp < G.bossMaxHp / 2;
  int period = (G.mode == MODE_CADET) ? 110 : 75;
  if (angry) period = period * 2 / 3;
  float orbSpeed = (G.mode == MODE_CADET) ? 2.4f : 3.4f;
  if (++G.bossAtk >= period) {
    G.bossAtk = 0;
    G.bossAtkCount++;
    float ox = G.bx, oy = G.by + 10, oz = G.bz + 45;
    if (G.bossAtkCount % 4 == 0) {
      // Ring of big orbs (3 hits each) closing in on the player.
      for (int k = 0; k < 6; k++) {
        float a = k / 6.0f * 6.2831853f;
        spawn_orb(ox, oy, oz, G.px + cosf(a) * 30, G.py + sinf(a) * 22, 0, orbSpeed * 0.8f, true);
      }
    } else {
      // Fan aimed at the player.
      int n = angry ? 5 : 3;
      for (int k = 0; k < n; k++) {
        float off = (k - (n - 1) / 2.0f) * 22;
        spawn_orb(ox, oy, oz, G.px + off, G.py, 0, orbSpeed, false);
      }
    }
  }
}

// ---- draw ------------------------------------------------------------------------------------
static void draw_stars(void) {
  // Stars are drawn as 2D points with a simple perspective projection.
  const float f = (SCR_H / 2) / tanf(T3D_DEG_TO_RAD(70.0f) / 2);
  for (int i = 0; i < NUM_STARS; i++) {
    star_t *s = &G.stars[i];
    float z = s->z - 70.0f;      // camera sits near z = +70
    if (z > -10) continue;
    int sx = SCR_W / 2 + (int)((s->x - G.px * 0.5f) / -z * f);
    int sy = SCR_H / 2 - (int)((s->y - G.py * 0.5f) / -z * f);
    if (sx < 0 || sy < 0 || sx >= SCR_W - 2 || sy >= SCR_H - 2) continue;
    int sz = (z > -250) ? 2 : 1;
    uint8_t b = (z > -400) ? 255 : 150;
    fill_rect(sx, sy, sx + sz, sy + sz, RGBA32(b, b, 255, 255));
  }
}

static void draw_ship(float x, float y, float z, float scale) {
  // Blink while invulnerable.
  if (G.invuln > 0 && (G.frame & 4)) return;
  float roll = -G.vx * 0.22f + G.roll;
  float pitch = G.vy * 0.08f;
  float yaw = -G.vx * 0.05f;
  draw_mesh(&M_SHIP, scale / 16.0f, pitch, yaw, roll, x, y, z);
}

static void draw_world(void) {
  // Lit, solid objects.
  t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH);

  for (int i = 0; i < MAX_ENEMIES; i++) {
    enemy_t *e = &G.enemies[i];
    if (!e->on) continue;
    float tilt = sinf(e->spin * 0.7f) * 0.25f;
    draw_mesh(e->elite ? &M_ELITE : &M_SAUCER, 1.5f / 16.0f, tilt + 0.2f, e->spin, 0, e->x, e->y, e->z);
  }

  if (G.state == ST_BOSS || G.state == ST_WARNING || (G.state == ST_WIN && G.stateTimer < 40)) {
    if (G.state == ST_BOSS || G.state == ST_WIN) {
      bool flash = G.bossFlash > 0 && (G.frame & 1);
      if (!flash) {
        float t = G.frame;
        draw_mesh(&M_KRAKEN, 2.0f / 8.0f, -0.15f, sinf(t * 0.02f) * 0.2f, 0, G.bx, G.by, G.bz);
        for (int k = 0; k < 6; k++) {
          float a = k / 6.0f * 6.2831853f + 0.5f;
          float ax = G.bx + cosf(a) * 34, az = G.bz + sinf(a) * 34;
          float sway = sinf(t * 0.05f + k * 1.3f) * 0.5f;
          // Tentacles reach towards the player (+Z) and writhe.
          draw_mesh(&M_TENTACLE, 2.0f / 8.0f, -0.9f + sway * 0.6f, a + sway, sway * 0.4f, ax, G.by - 10, az);
        }
      }
    }
  }

  if (G.state != ST_GAMEOVER || G.stateTimer < 2) draw_ship(G.px, G.py, 0, 1.0f);

  // Unlit glowing stuff: rings, lasers, orbs, debris.
  t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH | T3D_FLAG_NO_LIGHT);
  for (int i = 0; i < NUM_RINGS; i++)
    draw_mesh(&M_RING, 130.0f / 256.0f, 0, 0, G.frame * 0.002f + i * 0.2f, 0, 0, G.ringZ[i]);
  for (int i = 0; i < MAX_SHOTS; i++)
    if (G.shots[i].on) draw_mesh(&M_SHOT, 1.0f / 16.0f, 0, 0, 0, G.shots[i].x, G.shots[i].y, G.shots[i].z);
  for (int i = 0; i < MAX_ORBS; i++) {
    orb_t *o = &G.orbs[i];
    if (o->on) draw_mesh(o->big ? &M_BIGORB : &M_ORB, o->r / 128.0f, G.frame * 0.1f, G.frame * 0.13f, 0, o->x, o->y, o->z);
  }
  for (int i = 0; i < MAX_SHARDS; i++) {
    shard_t *s = &G.shards[i];
    if (s->on) draw_mesh(&M_SHARD, 1.6f / 64.0f, s->rx, s->ry, 0, s->x, s->y, s->z);
  }
}

static void text(float x, float y, const char *fmt, ...) {
  va_list va;
  va_start(va, fmt);
  rdpq_text_vprintf(NULL, FONT_DBG, x, y, fmt, va);
  va_end(va);
}

static void text_center(float y, const char *s) { text(SCR_W / 2 - strlen(s) * 4, y, "%s", s); }

static void draw_hud(void) {
  // Hearts
  for (int i = 0; i < G.maxHearts; i++) {
    color_t c = (i < G.hearts) ? RGBA32(240, 60, 90, 255) : RGBA32(60, 30, 50, 255);
    fill_rect(16 + i * 12, 16, 16 + i * 12 + 9, 25, c);
  }
  text(16, 40, "BOUNTY %06ld", G.bounty);
  text(SCR_W - 70, 24, "%s", G.mode == MODE_CADET ? "CADET" : "HUNTER");

  if (G.state == ST_PLAY) {
    // Progress to the boss.
    int w = 100 * G.waveTimer / WAVE_TIME;
    fill_rect(SCR_W / 2 - 51, 16, SCR_W / 2 + 51, 22, RGBA32(40, 20, 70, 255));
    fill_rect(SCR_W / 2 - 50, 17, SCR_W / 2 - 50 + w, 21, RGBA32(90, 230, 240, 255));
  }
  if (G.state == ST_BOSS && G.bossMaxHp > 0) {
    int w = 200 * G.bossHp / G.bossMaxHp;
    fill_rect(SCR_W / 2 - 101, SCR_H - 26, SCR_W / 2 + 101, SCR_H - 18, RGBA32(60, 10, 30, 255));
    fill_rect(SCR_W / 2 - 100, SCR_H - 25, SCR_W / 2 - 100 + w, SCR_H - 19, RGBA32(230, 60, 140, 255));
    text_center(SCR_H - 32, "SPACE KRAKEN");
  }
  // Targeting reticle: where your lasers will be at enemy depth.
  if (G.state == ST_PLAY || G.state == ST_WARNING || G.state == ST_BOSS) {
    T3DVec3 aim, world = {{G.px, G.py - 1, (G.state == ST_BOSS) ? G.bz : -110.0f}};
    t3d_viewport_calc_viewspace_pos(&viewport, &aim, &world);
    int ax = (int)aim.v[0], ay = (int)aim.v[1];
    if (ax > 8 && ay > 8 && ax < SCR_W - 8 && ay < SCR_H - 8) {
      color_t c = RGBA32(90, 240, 255, 255);
      fill_rect(ax - 7, ay, ax - 3, ay + 1, c); fill_rect(ax + 3, ay, ax + 7, ay + 1, c);
      fill_rect(ax, ay - 7, ax + 1, ay - 3, c); fill_rect(ax, ay + 3, ax + 1, ay + 7, c);
    }
  }
  if (G.paused) text_center(SCR_H / 2, "PAUSED");
}

static void render(void) {
  rdpq_attach(display_get(), display_get_zbuf());
  t3d_frame_start();
  t3d_viewport_attach(&viewport);
  t3d_screen_clear_color(RGBA32(14, 6, 30, 255));
  t3d_screen_clear_depth();

  draw_stars();

  // Back to 3D mode.
  t3d_frame_start();
  rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
  rdpq_mode_fog(RDPQ_FOG_STANDARD);
  rdpq_set_fog_color(RGBA32(14, 6, 30, 255));
  t3d_fog_set_range(320.0f, 780.0f);
  t3d_fog_set_enabled(true);

  uint8_t ambient[4] = {70, 60, 90, 0xFF};
  uint8_t sun[4] = {0xFF, 0xF0, 0xE0, 0xFF};
  T3DVec3 sunDir = {{-0.5f, 0.8f, 0.6f}};
  t3d_vec3_norm(&sunDir);
  t3d_light_set_ambient(ambient);
  t3d_light_set_directional(0, sun, &sunDir);
  t3d_light_set_count(1);

  matUsed = 0;
  if (G.state == ST_TITLE) {
    t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH | T3D_FLAG_NO_LIGHT);
    for (int i = 0; i < NUM_RINGS; i++)
      draw_mesh(&M_RING, 130.0f / 256.0f, 0, 0, G.frame * 0.002f + i * 0.2f, 0, 0, G.ringZ[i]);
    t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH);
    float t = G.frame * 0.02f;
    draw_mesh(&M_SHIP, 1.6f / 16.0f, 0.25f, t, sinf(t * 1.7f) * 0.3f, 0, -6, -10);
  } else {
    draw_world();
  }

  // ---- 2D overlay ----
  rdpq_sync_pipe();
  if (G.state == ST_TITLE) {
    text_center(36, "SNEAKY KRYPTID 64");
    text_center(50, "KRYPTIDS IN SPACE");
    text_center(170, G.mode == MODE_CADET ? "< CADET >" : "< HUNTER >");
    text_center(182, G.mode == MODE_CADET ? "EASY - 6 HEARTS" : "HARD - 3 HEARTS");
    if (G.frame & 32) text_center(204, "PRESS START");
    text_center(224, "v0.1 PROTOTYPE");
  } else {
    draw_hud();
    if (G.state == ST_WARNING && (G.frame & 16)) {
      text_center(100, "WARNING");
      text_center(114, "BOUNTY TARGET INBOUND");
    }
    if (G.state == ST_PLAY && G.stateTimer < 150) {
      text_center(96, "MISSION 1: KRAKEN LANE");
      text_center(110, "CLEAR THE LANE. BAG THE KRAKEN.");
    }
    if (G.state == ST_WIN && G.stateTimer > 60) {
      text_center(92, "BOUNTY CAPTURED!");
      text_center(108, "SPACE KRAKEN");
      text(SCR_W / 2 - 60, 128, "PAYOUT %06ld", G.bounty);
      if (G.frame & 32) text_center(160, "PRESS START");
    }
    if (G.state == ST_GAMEOVER && G.stateTimer > 50) {
      text_center(100, "GAME OVER");
      text(SCR_W / 2 - 60, 116, "BOUNTY %06ld", G.bounty);
      if (G.frame & 32) text_center(150, "PRESS START");
    }
  }
  rdpq_detach_show();
}

// ---- main ---------------------------------------------------------------------------------
int main(void) {
  debug_init_isviewer();
  debug_init_usblog();

  display_init(RESOLUTION_320x240, DEPTH_16_BPP, FB_COUNT, GAMMA_NONE, FILTERS_RESAMPLE_ANTIALIAS);
  rdpq_init();
  joypad_init();
  t3d_init((T3DInitParams){});
  rdpq_text_register_font(FONT_DBG, rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO));

  viewport = t3d_viewport_create_buffered(FB_COUNT);
  matPool = malloc_uncached(sizeof(T3DMat4FP) * MAT_PER_FRAME * FB_COUNT);
  models_build();

  srand(getentropy32());
  for (int i = 0; i < NUM_STARS; i++)
    G.stars[i] = (star_t){frandf(-400, 400), frandf(-300, 300), frandf(-900, 60)};
  G.mode = MODE_CADET;
  for (int i = 0; i < NUM_RINGS; i++) G.ringZ[i] = -i * 110.0f;
  set_state(ST_TITLE);

  for (;;) {
    frameIdx = (frameIdx + 1) % FB_COUNT;
    joypad_poll();
    joypad_inputs_t in = joypad_get_inputs(JOYPAD_PORT_1);
    joypad_buttons_t held = joypad_get_buttons_held(JOYPAD_PORT_1);
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);

    if (G.state != ST_TITLE && pressed.start &&
        (G.state == ST_PLAY || G.state == ST_BOSS || G.state == ST_WARNING)) {
      G.paused = !G.paused;
    }

    if (!G.paused) {
      G.frame++;
      switch (G.state) {
        case ST_TITLE: {
          G.stateTimer++;
          update_world();
          static int lastX = 0;
          int x = in.stick_x > 40 ? 1 : (in.stick_x < -40 ? -1 : 0);
          if (pressed.d_left || pressed.d_right || (x != 0 && lastX == 0))
            G.mode = (G.mode == MODE_CADET) ? MODE_HUNTER : MODE_CADET;
          lastX = x;
          if (pressed.start || pressed.a) { reset_run(); set_state(ST_PLAY); }
          break;
        }
        case ST_PLAY:
          G.stateTimer++;
          update_player(in, held, pressed);
          update_world(); update_shots(); update_enemies(); update_orbs();
          if (G.state != ST_PLAY) break;
          G.waveTimer++;
          if (--G.spawnTimer <= 0) { spawn_wave(); G.spawnTimer = 260 + rand() % 80; }
          if (G.waveTimer >= WAVE_TIME) set_state(ST_WARNING);
          break;
        case ST_WARNING:
          G.stateTimer++;
          update_player(in, held, pressed);
          update_world(); update_shots(); update_enemies(); update_orbs();
          if (G.state == ST_WARNING && G.stateTimer > 150) {
            G.bossMaxHp = G.bossHp = (G.mode == MODE_CADET) ? 60 : 110;
            G.bx = 0; G.by = 10; G.bz = -800;
            set_state(ST_BOSS);
          }
          break;
        case ST_BOSS:
          update_player(in, held, pressed);
          update_world(); update_shots(); update_orbs(); update_enemies();
          if (G.state == ST_BOSS) update_boss();
          break;
        case ST_WIN:
        case ST_GAMEOVER:
          G.stateTimer++;
          update_world();
          for (int i = 0; i < MAX_ORBS; i++) G.orbs[i].on = false;
          if (G.stateTimer > 60 && (pressed.start || pressed.a)) set_state(ST_TITLE);
          break;
      }
    }

    // Camera trails the ship and leans with it.
    float camX = G.state == ST_TITLE ? 0 : G.px * 0.55f;
    float camY = G.state == ST_TITLE ? 0 : G.py * 0.55f;
    T3DVec3 camPos = {{camX, camY + 16, 70}};
    T3DVec3 camTarget = {{camX + G.vx * 3, camY + 4, -120}};
    t3d_viewport_set_projection(&viewport, T3D_DEG_TO_RAD(70.0f), 10.0f, 800.0f);
    t3d_viewport_look_at(&viewport, &camPos, &camTarget, &(T3DVec3){{-G.vx * 0.04f, 1, 0}});

    render();
  }
  return 0;
}
