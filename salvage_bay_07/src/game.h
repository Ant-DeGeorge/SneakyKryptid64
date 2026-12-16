/* Sneaky Kryptid 64 - Salvage Bay 07 (N64 demo)
 * Shared declarations. World units are metres (glTF space: Y up, +Z toward the airlock).
 * Models are converted with --base-scale=64, so 1 m = 64 model units.
 */
#pragma once
#include <libdragon.h>
#include <t3d/t3d.h>
#include <t3d/t3dmath.h>
#include <t3d/t3dmodel.h>
#include <t3d/t3dskeleton.h>
#include <t3d/t3danim.h>
#include <t3d/tpx.h>
#include <math.h>
#include <string.h>
#include <stdbool.h>

#define FB_COUNT 3
#define U 64.0f
#define PI_F 3.14159265f

static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float angdiff(float a, float b) {
  float d = fmodf(b - a, 2 * PI_F);
  if (d > PI_F) d -= 2 * PI_F;
  if (d < -PI_F) d += 2 * PI_F;
  return d;
}
static inline float hyp2(float x, float z) { return sqrtf(x * x + z * z); }

/* ---------- models ---------- */
enum {
  MDL_SHELL, MDL_TRAV, MDL_DRESS, MDL_COOL,
  MDL_GRAUL, MDL_REDCAP, MDL_LESHY, MDL_JACK, MDL_AIRLOCK,
  MDL_CRATE, MDL_CRATE_OPEN, MDL_WARDCRATE, MDL_PUMP, MDL_PUMP_L, MDL_CAGE, MDL_CAGE_BROKEN,
  MDL_LIFT, MDL_LANTERN, MDL_TERMINAL, MDL_BEACON, MDL_FLAIL, MDL_BLASTER, MDL_GRINDY, MDL_FOOTPRINT,
  MDL_COUNT
};
typedef struct { int model; float x, y, z, rot; } LevelProp;
typedef struct { float x0, y0, z0, x1, y1, z1; int flags; } AABB;

/* ---------- animation helper (cross-fades between clips) ---------- */
#define ANIM_MAX 9
typedef struct {
  T3DModel *model;
  T3DSkeleton skel, skelB;
  T3DAnim anim[ANIM_MAX];
  int count, cur, prev;
  float blend, blendTime;
} Animator;
void animator_init(Animator *a, T3DModel *m, const char *const *names, int n);
void animator_play(Animator *a, int idx, bool restart, bool loop, float speed);
void animator_update(Animator *a, float dt);
bool animator_done(Animator *a);
const T3DMat4FP *animator_bone(Animator *a, int bone);

/* ---------- audio ---------- */
enum {
  SFX_JUMP, SFX_LAND, SFX_FLAIL, SFX_CLANG, SFX_ZAP, SFX_STUN, SFX_GOB, SFX_GOB2, SFX_KO, SFX_CRATE,
  SFX_CRITTER, SFX_CAGE, SFX_HURT, SFX_SPLASH, SFX_SIREN, SFX_OPEN, SFX_ROAR, SFX_UI, SFX_UIBACK,
  SFX_TICK, SFX_POWERDOWN, SFX_STEP, SFX_BOSSDOWN, SFX_PAUSE, SFX_COUNT
};
enum { MUS_NONE = -1, MUS_TITLE, MUS_BAY, MUS_CHASE, MUS_WIN, MUS_FAIL, MUS_COUNT };
void audio_setup(void);
void sfx(int id);
void sfx_at(int id, float x, float z);
void music(int id);
void audio_tick(void);
void audio_duck(bool on);

/* ---------- input ---------- */
typedef struct {
  float sx, sy;            /* stick, -1..1, sy +1 = up */
  bool a, b, z, start, l, r, cl, cr, cu, cd, du, dd;   /* held */
  bool pa, pb, pz, pstart, pl, pr, pcu, pcd, pdu, pdd; /* pressed this frame */
  bool holdA;
} Input;
extern Input IN;
void input_poll(void);

/* ---------- game ---------- */
typedef struct { float x, y, z, vx, vy, vz, r, h; bool grounded; int ground; } Body;

typedef enum { ST_SPLASH, ST_TITLE, ST_BRIEF, ST_PLAY, ST_PAUSE, ST_FAIL, ST_DEBRIEF, ST_STINGER } GameState;
extern GameState gstate;
extern float gtime;        /* wall time since boot */

typedef struct {
  Body b; Animator an;
  float homeX, homeZ, tx, tz, face, t, stun, ko, cd, retreat, hurt, kx, kz, barkT;
  int hp; bool active, down;
} Goblin;

typedef struct {
  float x, y, z; bool open; float hop; /* <0: riding */ float sx, sy, sz;
  Animator an; int seat;
} Cage;

typedef struct { float x, y, z; bool got; } Crate;

typedef enum { LS_WATCH, LS_DROP, LS_HUNT, LS_WINDUP, LS_LUNGE, LS_STAGGER, LS_FLEE, LS_GONE } LeshyMode;
typedef struct {
  Body b; Animator an; LeshyMode mode;
  float face, t, modeT, slow, kx, kz, cd, dropFx, dropFy, dropFz, lx, lz, flash;
  int hp;
} Leshy;

#define LESHY_HP 6
#define GOBLIN_COUNT 5
#define MAX_BOLTS 6
typedef struct { float x, y, z, vx, vz, life; } Bolt;

typedef struct {
  float t;              /* run time */
  int hp, crates, critters, kos, dmg, dunk;
  float inv, energy, eDelay, coyote, buffer, att, shootT, face;
  bool attHit, incident, open, leshyBeaten, done;
  float safeX, safeY, safeZ;
  float liftY, liftDir, liftWait; bool liftPowered;
  float camYaw, camManual, camDist, camX, camY, camZ, shake;
  float lookUp;   /* menu cameras aim above Graul so he sits under the logo */
  float msgT, bannerT; char msg[96], banner[40];
  float incidentT, doorT, hurtFlash, stepT, landT, rumbleT;
  int order[3];
  float extractT;
} Run;
extern Run R;
extern Body P;
extern Goblin GOB[];
extern Cage CAGES[3];
extern Crate CRATES[3];
extern Leshy LES;
extern Bolt BOLTS[MAX_BOLTS];
extern Animator GRAUL;
extern float grindyT, grindyX, grindyZ, grindyUp;

void world_new_run(void);
void world_update(float dt);
float world_ground_at(float x, float z, float y, float r);
void say(const char *msg, float secs);
void banner(const char *msg, float secs);

/* particles */
void fx_burst(float x, float y, float z, int n, uint32_t rgba, float spd, float life);
void fx_update(float dt);

/* ---------- render ---------- */
void render_init(void);
void render_world(float dt, bool hud);
void render_stinger_scene(float t);
extern T3DModel *MODELS[MDL_COUNT];
extern T3DViewport VP;
extern int FRAME;

/* ---------- ui ---------- */
enum { FONT_BODY = 1, FONT_HUD, FONT_BIG, FONT_SMALL };
void ui_init(void);
void ui_hud(void);
void ui_state_draw(void);
void ui_state_update(float dt);
void ui_enter(GameState s);

/* bot (input-only autopilot used by the play-test builds) */
#ifdef AUTOPLAY
void bot_think(float dt);
extern int BOT_ROUTE;
#endif
