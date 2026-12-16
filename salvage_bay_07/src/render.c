/* 3D rendering: Bay 07, props, characters, shadows, coolant, particles and the end stinger. */
#include "game.h"
#include "level_data.h"

T3DModel *MODELS[MDL_COUNT];
T3DViewport VP;
int FRAME;
extern TPXParticleS16 *PARTBUF;
extern int PARTCOUNT;

static const char *const MODEL_FILES[MDL_COUNT] = {
  "Bay07_Shell", "Bay07_Traversal", "Bay07_Dressing", "Bay07_Coolant",
  "Graul", "Redcap", "Leshy", "Jackalope", "AirlockDoor",
  "GoldCrate", "GoldCrate_Open", "WardCrate", "PumpHousing", "PumpHousing_L", "CritterCage", "CritterCage_Broken",
  "FreightLift_Platform", "LanternPost", "CRT_Terminal", "EmergencyBeacon", "Flail", "Blaster", "Grindylow_Lurk", "FootprintDecal",
};
static rspq_block_t *BLOCK[MDL_COUNT];
static rspq_block_t *staticBlock;
static T3DMat4FP *matIdentity, *matStatic;
static T3DSkeleton skAir; static T3DAnim aLocked, aOpen, aOpened; static bool airOpening;
static int boneHand = -1, bonePack = -1, boneStow = -1;
static T3DVertPacked *shadowVerts;
static T3DMat4FP *matShadow; /* per frame: up to 12 shadows */
#define MAX_DYN 48
static T3DMat4FP *matDyn;   /* per frame dynamic matrices */
static int dynN;

/* N64_Glow faces stay unlit and unfogged (eyes, lamps, circuits); gold crates skip fog so
 * crate 2 is still visible from spawn, as the Blender handoff asks. */
static void patch_materials(T3DModel *m, bool noFogAll) {
  T3DModelIter it = t3d_model_iter_create(m, T3D_CHUNK_TYPE_MATERIAL);
  while (t3d_model_iter_next(&it)) {
    bool glow = it.material->name && strncmp(it.material->name, "N64_Glow", 8) == 0;
    if (glow) { it.material->renderFlags |= T3D_FLAG_NO_LIGHT; it.material->fogMode = T3D_FOG_MODE_DISABLED; }
    if (noFogAll) it.material->fogMode = T3D_FOG_MODE_DISABLED;
  }
}

static float dynX, dynY, dynZ;
static void light_at(float x, float y, float z);
static T3DMat4FP *dyn_mat(float x, float y, float z, float rotY, float s) {
  dynX = x; dynY = y; dynZ = z;
  if (dynN >= MAX_DYN) dynN = MAX_DYN - 1;
  T3DMat4FP *m = &matDyn[FRAME * MAX_DYN + dynN++];
  t3d_mat4fp_from_srt_euler(m, (float[3]){s, s, s}, (float[3]){0, rotY, 0}, (float[3]){x * U, y * U, z * U});
  return m;
}

void render_init(void) {
  for (int i = 0; i < MDL_COUNT; i++) {
    char path[48]; snprintf(path, sizeof path, "rom:/%s.t3dm", MODEL_FILES[i]);
    MODELS[i] = t3d_model_load(path);
    patch_materials(MODELS[i], i == MDL_CRATE || i == MDL_CRATE_OPEN);
  }
  VP = t3d_viewport_create_buffered(FB_COUNT);
  matIdentity = malloc_uncached(sizeof(T3DMat4FP));
  t3d_mat4fp_identity(matIdentity);
  matDyn = malloc_uncached(sizeof(T3DMat4FP) * MAX_DYN * FB_COUNT);
  matShadow = malloc_uncached(sizeof(T3DMat4FP) * 12 * FB_COUNT);

  /* skinned models: one block per model, the skeleton is bound per instance */
  T3DSkeleton tmp[MDL_COUNT];
  for (int i = 0; i < MDL_COUNT; i++) {
    bool skinned = t3d_model_get_skeleton(MODELS[i]) != NULL;
    rspq_block_begin();
    if (skinned) { tmp[i] = t3d_skeleton_create_buffered(MODELS[i], FB_COUNT); t3d_model_draw_skinned(MODELS[i], &tmp[i]); }
    else t3d_model_draw(MODELS[i]);
    BLOCK[i] = rspq_block_end();
  }

  /* static props merged into one display block */
  matStatic = malloc_uncached(sizeof(T3DMat4FP) * LEVEL_PROP_COUNT);
  for (int i = 0; i < LEVEL_PROP_COUNT; i++) {
    const LevelProp *p = &LEVEL_PROPS[i];
    t3d_mat4fp_from_srt_euler(&matStatic[i], (float[3]){1, 1, 1}, (float[3]){0, T3D_DEG_TO_RAD(p->rot), 0}, (float[3]){p->x * U, p->y * U, p->z * U});
  }
  rspq_block_begin();
  t3d_matrix_push(matIdentity);
  rspq_block_run(BLOCK[MDL_SHELL]);
  rspq_block_run(BLOCK[MDL_TRAV]);
  rspq_block_run(BLOCK[MDL_DRESS]);
  t3d_matrix_pop(1);
  for (int i = 0; i < LEVEL_PROP_COUNT; i++) {
    t3d_matrix_push(&matStatic[i]);
    rspq_block_run(BLOCK[LEVEL_PROPS[i].model]);
    t3d_matrix_pop(1);
  }
  staticBlock = rspq_block_end();

  skAir = t3d_skeleton_create_buffered(MODELS[MDL_AIRLOCK], FB_COUNT);
  aLocked = t3d_anim_create(MODELS[MDL_AIRLOCK], "Locked"); t3d_anim_attach(&aLocked, &skAir);
  aOpen = t3d_anim_create(MODELS[MDL_AIRLOCK], "Open"); t3d_anim_attach(&aOpen, &skAir); t3d_anim_set_looping(&aOpen, false);
  aOpened = t3d_anim_create(MODELS[MDL_AIRLOCK], "Opened"); t3d_anim_attach(&aOpened, &skAir);

  T3DSkeleton sg = t3d_skeleton_create(MODELS[MDL_GRAUL]);
  boneHand = t3d_skeleton_find_bone(&sg, "ATT_Hand_R");
  bonePack = t3d_skeleton_find_bone(&sg, "ATT_Pack");
  boneStow = t3d_skeleton_find_bone(&sg, "ATT_Stow");
  t3d_skeleton_destroy(&sg);

  /* blob shadow: 8-sided fan, dark centre fading to the rim */
  shadowVerts = malloc_uncached(sizeof(T3DVertPacked) * 5);
  uint16_t up = t3d_vert_pack_normal(&(T3DVec3){{0, 1, 0}});
  int16_t pos[10][3]; uint32_t col[10];
  pos[0][0] = 0; pos[0][1] = 0; pos[0][2] = 0; col[0] = 0x000000A0;
  for (int i = 0; i < 8; i++) {
    float a = i * 2 * PI_F / 8;
    pos[i + 1][0] = (int16_t)(sinf(a) * U); pos[i + 1][1] = 0; pos[i + 1][2] = (int16_t)(cosf(a) * U); col[i + 1] = 0x00000000;
  }
  pos[9][0] = pos[9][1] = pos[9][2] = 0; col[9] = 0;
  for (int i = 0; i < 5; i++) {
    shadowVerts[i] = (T3DVertPacked){
      .posA = {pos[i * 2][0], pos[i * 2][1], pos[i * 2][2]}, .rgbaA = col[i * 2], .normA = up,
      .posB = {pos[i * 2 + 1][0], pos[i * 2 + 1][1], pos[i * 2 + 1][2]}, .rgbaB = col[i * 2 + 1], .normB = up};
  }
  PARTBUF = malloc_uncached(sizeof(TPXParticleS16) * 120);
  memset(PARTBUF, 0, sizeof(TPXParticleS16) * 120);
}

/* ---- view culling: the RSP skins every vertex of a skinned draw, so off-screen and far
   characters are skipped (asset sweep: ~2-3 skinned characters per view hold 60 FPS) ---- */
static float cEx, cEy, cEz, cFx, cFy, cFz;
static int skinBudget;
uint32_t PERF_WAIT_US;
#ifndef PERF
#define PERF 0
#endif
#define CULL_TAN 0.84f   /* tan(40 deg): horizontal half-FOV of 55 deg vertical at 4:3, plus margin */
static bool in_view(float x, float y, float z, float r, float maxD) {
  float dx = x - cEx, dy = y - cEy, dz = z - cEz;
  float along = dx * cFx + dy * cFy + dz * cFz;
  if (along < -r) return false;
  float d2 = dx * dx + dy * dy + dz * dz;
  if (d2 > (maxD + r) * (maxD + r)) return false;
  float perp2 = d2 - along * along;
  float lim = fmaxf(along, 0) * CULL_TAN + r * 1.3f;
  return perp2 <= lim * lim;
}
static float view_dist2(float x, float y, float z) {
  float dx = x - cEx, dy = y - cEy, dz = z - cEz; return dx * dx + dy * dy + dz * dz;
}

static void draw_model(int mdl, T3DMat4FP *m) { light_at(dynX, dynY + 0.8f, dynZ); t3d_matrix_push(m); rspq_block_run(BLOCK[mdl]); t3d_matrix_pop(1); }
static void draw_skinned(int mdl, Animator *a, T3DMat4FP *m) {
  if (PERF & 16) return;
  light_at(dynX, dynY + 0.8f, dynZ);
  t3d_matrix_push(m); t3d_skeleton_use(&a->skel); rspq_block_run(BLOCK[mdl]); t3d_matrix_pop(1);
}

static int shadowN;
static void draw_shadow(float x, float z, float y, float r) {
  if (shadowN >= 12) return;
  float g = world_ground_at(x, z, y + 0.05f, 0.05f);
  if (g < -0.6f) return; /* over the coolant: no floor to land on */
  float h = y - g, s = r * clampf(1 - h * 0.08f, 0.45f, 1.0f);
  T3DMat4FP *m = &matShadow[FRAME * 12 + shadowN++];
  t3d_mat4fp_from_srt_euler(m, (float[3]){s, 1, s}, (float[3]){0, 0, 0}, (float[3]){x * U, (g + 0.03f) * U, z * U});
  t3d_matrix_push(m);
  t3d_vert_load(shadowVerts, 0, 10);
  for (int i = 1; i <= 8; i++) t3d_tri_draw(0, i, i == 8 ? 1 : i + 1);
  t3d_tri_sync();
  t3d_matrix_pop(1);
}

/* Fog and light presets */
static color_t FOG_NORMAL = {0x1a, 0x2a, 0x5c, 0xff};

/* N64-style per-object lighting: no RSP point lights (they cost ~8 ms a frame here).
   The CPU works out how much lamp / beacon light reaches each object and folds it into
   that object's ambient colour before its draw. */
static const float LAMPS[5][3] = {{-8, 2.6f, 14}, {8, 2.6f, 14}, {-14, 2.6f, -2}, {18, 2.6f, -8}, {0, 9.0f, -19.6f}};
static uint8_t AMB0[3];
static bool litInc; static float litT;
static void setup_lights(bool incident, float t) {
  uint8_t amb[4], dir[4] = {0x58, 0x5c, 0x70, 0xff};
  T3DVec3 ld = {{-0.4f, 1.0f, -0.6f}}; t3d_vec3_norm(&ld);
  if (!incident) { amb[0] = 0x9c; amb[1] = 0xa0; amb[2] = 0xb4; }
  else {
    float k = 0.5f + 0.5f * sinf(t * 5);
    amb[0] = (uint8_t)(0x70 + 0x40 * k); amb[1] = 0x34; amb[2] = 0x3c;
    dir[0] = 0x30; dir[1] = 0x14; dir[2] = 0x18;
  }
  amb[3] = 0xff;
  AMB0[0] = amb[0]; AMB0[1] = amb[1]; AMB0[2] = amb[2];
  litInc = incident; litT = t;
  t3d_light_set_ambient(amb);
  t3d_light_set_directional(0, dir, &ld);
  t3d_light_set_count(1);
}
static void light_at(float x, float y, float z) {
  float r = AMB0[0], g = AMB0[1], b = AMB0[2];
  if (!litInc) {
    for (int i = 0; i < 5; i++) {
      float dx = LAMPS[i][0] - x, dy = (LAMPS[i][1] - y) * 0.7f, dz = LAMPS[i][2] - z;
      float d2 = dx * dx + dy * dy + dz * dz;
      if (d2 > 81) continue;
      float k = (1 - d2 / 81) * (1.0f + sinf(litT * 9 + i * 3) * 0.05f);
      r += 0x70 * k; g += 0x40 * k; b += 0x08 * k;
    }
  } else {
    float k = 0.5f + 0.5f * sinf(litT * 7);
    float dx = x, dz = z - 19.5f, d2 = dx * dx + dz * dz;
    if (d2 < 100) { float f = (1 - d2 / 100); r += 0x80 * f * (0.6f + 0.4f * k); g += 0x10 * f; b += 0x10 * f; }
  }
  uint8_t a[4] = {(uint8_t)fminf(r, 255), (uint8_t)fminf(g, 255), (uint8_t)fminf(b, 255), 0xff};
  t3d_light_set_ambient(a);
}

static void begin_alpha_geometry(void) {
  rdpq_sync_pipe();
  rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
  rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
  rdpq_mode_zbuf(true, false);
  rdpq_mode_fog(0);
  t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH | T3D_FLAG_NO_LIGHT);
}

static void draw_particles(void) {
  if (PARTCOUNT <= 0) return;
  rdpq_sync_pipe();
  rdpq_set_mode_standard();
  rdpq_mode_zbuf(true, false);
  rdpq_mode_zoverride(true, 0, 0);
  rdpq_mode_combiner(RDPQ_COMBINER1((PRIM, 0, ENV, 0), (0, 0, 0, 1)));
  rdpq_set_env_color((color_t){0xff, 0xff, 0xff, 0xff});
  tpx_state_from_t3d();
  tpx_matrix_push(matIdentity);
  tpx_state_set_scale(0.5f, 0.5f);
  tpx_particle_draw_s16(PARTBUF, PARTCOUNT);
  tpx_matrix_pop(1);
}

/* ---------------------------------------------------------------- */
void render_world(float dt, bool hud) {
  (void)hud;
  dynN = 0; shadowN = 0;
  float t = R.t;
  bool inc = R.incident;

  /* camera */
  float sx = 0, sy = 0;
  if (R.shake > 0) { sx = sinf(gtime * 63) * R.shake * 0.5f; sy = cosf(gtime * 51) * R.shake * 0.4f; }
  T3DVec3 eye = {{(R.camX + sx) * U, (R.camY + sy) * U, R.camZ * U}};
  float lx = P.x, ly = P.y + 1.3f + R.lookUp, lz = P.z;
  /* cinematic beat: glance at the Leshy as it leaps */
  if (LES.mode == LS_DROP && LES.modeT > -0.6f) {
    float k = clampf((LES.modeT + 0.6f) / 0.5f, 0, 1) * 0.6f;
    lx = lerpf(lx, LES.b.x, k); ly = lerpf(ly, LES.b.y + 2, k); lz = lerpf(lz, LES.b.z, k);
  }
  T3DVec3 tgt = {{lx * U, ly * U, lz * U}};
  { cEx = R.camX; cEy = R.camY; cEz = R.camZ;
    float fx = lx - cEx, fy = ly - cEy, fz = lz - cEz, fl = sqrtf(fx * fx + fy * fy + fz * fz);
    if (fl < 1e-3f) fl = 1;
    cFx = fx / fl; cFy = fy / fl; cFz = fz / fl; skinBudget = 4; }
  t3d_viewport_set_projection(&VP, T3D_DEG_TO_RAD(55.0f), 0.3f * U, 70.0f * U);
  t3d_viewport_look_at(&VP, &eye, &tgt, &(T3DVec3){{0, 1, 0}});

  { uint32_t a = get_ticks(); surface_t *fb = display_get(); PERF_WAIT_US += TICKS_TO_US(get_ticks() - a); rdpq_attach(fb, display_get_zbuf()); }
  t3d_frame_start();
  t3d_viewport_attach(&VP);

  color_t fog = FOG_NORMAL;
  if (inc) { float k = 0.5f + 0.5f * sinf(t * 5); fog = (color_t){(uint8_t)(0x30 + 0x20 * k), 0x0c, 0x18, 0xff}; }
  t3d_screen_clear_color(fog);
  t3d_screen_clear_depth();
  rdpq_mode_fog(RDPQ_FOG_STANDARD);
  rdpq_set_fog_color(fog);
  t3d_fog_set_range(10.0f * U, 46.0f * U);
  t3d_fog_set_enabled(true);
  setup_lights(inc, t);
  if (PERF & 2) { t3d_fog_set_enabled(false); rdpq_mode_fog(0); }
  t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH | T3D_FLAG_CULL_BACK);

  if (!(PERF & 4)) rspq_block_run(staticBlock);

  /* lift platform */
  draw_model(MDL_LIFT, dyn_mat(LIFT_X, R.liftY, LIFT_Z, 0, 1));
  /* emergency beacons only once the power is out */
  if (inc) for (int i = 0; i < LEVEL_BEACON_COUNT; i++) {
    const LevelProp *b = &LEVEL_BEACONS[i];
    draw_model(MDL_BEACON, dyn_mat(b->x, b->y, b->z, T3D_DEG_TO_RAD(b->rot) + t * 4, 1));
  }
  /* airlock */
  if (R.open && !airOpening && aOpen.time == 0) { airOpening = true; t3d_anim_set_time(&aOpen, 0); t3d_anim_set_playing(&aOpen, true); }
  if (!R.open) { airOpening = false; t3d_anim_set_time(&aOpen, 0); t3d_anim_update(&aLocked, dt); }
  else if (t3d_anim_is_playing(&aOpen)) t3d_anim_update(&aOpen, dt);
  else t3d_anim_update(&aOpened, dt);
  t3d_skeleton_update(&skAir);
  t3d_matrix_push(dyn_mat(AIRLOCK_X, 0, AIRLOCK_Z, PI_F, 1));
  t3d_skeleton_use(&skAir); rspq_block_run(BLOCK[MDL_AIRLOCK]);
  t3d_matrix_pop(1);

  /* gold crates */
  for (int i = 0; i < 3; i++) {
    Crate *c = &CRATES[i];
    if (c->got) continue;
    draw_model(MDL_CRATE, dyn_mat(c->x, c->y + 0.15f + sinf(t * 3 + c->x) * 0.12f, c->z, t * 1.6f + i, 1));
  }
  /* cages + jackalopes */
  for (int i = 0; i < 3; i++) {
    Cage *c = &CAGES[i];
    draw_model(c->open ? MDL_CAGE_BROKEN : MDL_CAGE, dyn_mat(c->x, c->y, c->z, 0, 1));
    if (!c->open) {
      /* caged critters past ~18 m are a few pixels behind bars: cage only */
      if (!in_view(c->x, c->y + 0.5f, c->z, 0.8f, 18)) continue;
      float bob = fabsf(sinf(t * 5 + c->z)) * 0.08f;
      draw_skinned(MDL_JACK, &c->an, dyn_mat(c->x, c->y + 0.12f + bob, c->z, sinf(t * 2 + c->x) * 0.6f, 1));
    } else if (c->hop > 0) {
      float k = fminf(1, c->hop / 0.7f);
      float x = lerpf(c->sx, P.x, k), y = lerpf(c->sy, P.y + 2, k) + sinf(k * PI_F) * 2.4f, z = lerpf(c->sz, P.z, k);
      draw_skinned(MDL_JACK, &c->an, dyn_mat(x, y, z, atan2f(P.x - c->sx, P.z - c->sz), 1));
    }
  }

  /* Graul (blinks while invulnerable) */
  bool show = !(R.inv > 0 && ((int)(R.inv * 16) & 1)) && !(R.done && R.extractT > 0.5f);
  { /* near-clip guard: never render Graul's insides if the eye ends up inside him */
    float ex = R.camX - P.x, ey = R.camY - (P.y + 1.0f), ez = R.camZ - P.z;
    if (ex * ex + ey * ey + ez * ez < 1.2f * 1.2f) show = false;
  }
  if (show) {
    T3DMat4FP *gm = dyn_mat(P.x, P.y, P.z, R.face, 1);
    light_at(P.x, P.y + 1.0f, P.z);
    t3d_matrix_push(gm);
    t3d_skeleton_use(&GRAUL.skel);
    rspq_block_run(BLOCK[MDL_GRAUL]);
    /* weapon in the hand while attacking, flail mag-locked to the pack otherwise */
    bool swinging = R.att > 0 || (GRAUL.cur == 6 && !animator_done(&GRAUL));
    bool shooting = R.shootT > 0;
    if (boneHand >= 0 && (swinging || shooting)) {
      t3d_matrix_push(animator_bone(&GRAUL, boneHand));
      rspq_block_run(BLOCK[shooting && !swinging ? MDL_BLASTER : MDL_FLAIL]);
      t3d_matrix_pop(1);
    }
    if (boneStow >= 0 && !swinging) {
      t3d_matrix_push(animator_bone(&GRAUL, boneStow));
      rspq_block_run(BLOCK[MDL_FLAIL]);
      t3d_matrix_pop(1);
    }
    /* rescued critters ride the pack */
    if (bonePack >= 0) for (int i = 0; i < 3; i++) {
      Cage *c = &CAGES[i];
      if (!c->open || c->hop >= 0) continue;
      t3d_matrix_push(animator_bone(&GRAUL, bonePack));
      static const float seatX[3] = {0, -0.28f, 0.28f};
      t3d_matrix_push(dyn_mat(seatX[c->seat % 3] / 0.62f * 0.62f, 0.02f * c->seat, 0, 0, 0.62f));
      t3d_skeleton_use(&c->an.skel); rspq_block_run(BLOCK[MDL_JACK]);
      t3d_matrix_pop(2);
    }
    t3d_matrix_pop(1);
  }

  /* the Leshy first: the boss always gets a skinned slot when on screen */
  if (LES.mode != LS_GONE && in_view(LES.b.x, LES.b.y + 2, LES.b.z, 3.0f, 60)) {
    skinBudget--;
    float bob = LES.mode == LS_HUNT ? fabsf(sinf(LES.t * 6)) * 0.08f : 0;
    draw_skinned(MDL_LESHY, &LES.an, dyn_mat(LES.b.x, LES.b.y + bob, LES.b.z, LES.face, 1));
  }
  /* Redcaps: visible ones, nearest first, within what's left of the skinned budget */
  {
    int ord[GOBLIN_COUNT], n = 0; float dd[GOBLIN_COUNT];
    for (int i = 0; i < GOBLIN_COUNT; i++) {
      Goblin *g = &GOB[i];
      if (!g->active || !in_view(g->b.x, g->b.y + 0.7f, g->b.z, 1.0f, 40)) continue;
      float q = view_dist2(g->b.x, g->b.y, g->b.z);
      int k = n++;
      while (k > 0 && dd[k - 1] > q) { dd[k] = dd[k - 1]; ord[k] = ord[k - 1]; k--; }
      dd[k] = q; ord[k] = i;
    }
    for (int k = 0; k < n && skinBudget > 0; k++, skinBudget--) {
      Goblin *g = &GOB[ord[k]];
      float hy = g->hurt > 0 ? 0.1f : 0;
      draw_skinned(MDL_REDCAP, &g->an, dyn_mat(g->b.x, g->b.y + hy, g->b.z, g->face, 1));
    }
  }
  /* grindylow lurking in the coolant */
  if (grindyUp > 0.01f && !inc) {
    float face = atan2f(P.x - grindyX, P.z - grindyZ);
    draw_model(MDL_GRINDY, dyn_mat(grindyX, -0.55f - (1 - grindyUp) * 1.3f, grindyZ, face, 1));
  }

  /* blob shadows */
  if (PERF & 32) { rdpq_sync_pipe(); return; }
  begin_alpha_geometry();
  if (show) draw_shadow(P.x, P.z, P.y, 0.55f);
  for (int i = 0; i < GOBLIN_COUNT; i++) if (GOB[i].active) draw_shadow(GOB[i].b.x, GOB[i].b.z, GOB[i].b.y, 0.45f);
  if (LES.mode >= LS_DROP && LES.mode != LS_GONE) draw_shadow(LES.b.x, LES.b.z, LES.b.y, 0.8f);
  for (int i = 0; i < 3; i++) if (!CRATES[i].got) draw_shadow(CRATES[i].x, CRATES[i].z, CRATES[i].y + 0.2f, 0.5f);

  /* coolant last (translucent), gently heaving */
  rdpq_sync_pipe();
  rdpq_mode_blender(0);
  rdpq_mode_zbuf(true, true);
  t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH | T3D_FLAG_CULL_BACK);
  draw_model(MDL_COOL, dyn_mat(0, sinf(t * 1.3f) * 0.04f, 0, 0, 1));

  draw_particles();
  rdpq_sync_pipe();
}

/* ---------------------------------------------------------------- */
/* End stinger: back aboard the tug. Three crates, one lid open, wet tracks leading away. */
void render_stinger_scene(float t) {
  dynN = 0;
  float a = -0.5f + t * 0.03f;
  T3DVec3 eye = {{sinf(a) * 5.2f * U, 2.2f * U, (cosf(a) * 5.2f + 1) * U}};
  T3DVec3 tgt = {{0.3f * U, 1.7f * U, -0.5f * U}};  /* objects sit low in frame, under the text panel */
  t3d_viewport_set_projection(&VP, T3D_DEG_TO_RAD(50.0f), 0.3f * U, 40.0f * U);
  t3d_viewport_look_at(&VP, &eye, &tgt, &(T3DVec3){{0, 1, 0}});
  rdpq_attach(display_get(), display_get_zbuf());
  t3d_frame_start();
  t3d_viewport_attach(&VP);
  color_t fog = {0x08, 0x0a, 0x14, 0xff};
  t3d_screen_clear_color(fog);
  t3d_screen_clear_depth();
  rdpq_mode_fog(RDPQ_FOG_STANDARD);
  rdpq_set_fog_color(fog);
  t3d_fog_set_range(3.0f * U, 14.0f * U);
  t3d_fog_set_enabled(true);
  uint8_t amb[4] = {0x58, 0x5c, 0x74, 0xff};
  t3d_light_set_ambient(amb);
  AMB0[0] = amb[0]; AMB0[1] = amb[1]; AMB0[2] = amb[2]; litInc = true; /* per-object pass adds nothing here */
  uint8_t lc[4] = {0xff, 0xb0, 0x60, 0xff};
  float fl = 1 + sinf(t * 11) * 0.04f + sinf(t * 3.7f) * 0.03f;
  T3DVec3 lp = {{-1.6f * U, 2.2f * U, 0.6f * U}};
  t3d_light_set_point(0, lc, &lp, 0.18f * fl, false);
  t3d_light_set_count(1);
  t3d_state_set_drawflags(T3D_FLAG_SHADED | T3D_FLAG_DEPTH | T3D_FLAG_CULL_BACK);

  /* hold floor: reuse the bay shell, seen from inside a small pool of light */
  draw_model(MDL_SHELL, dyn_mat(0, 0, 0, 0, 1));
  draw_model(MDL_LANTERN, dyn_mat(-1.6f, 0, 0.6f, 0, 1));
  draw_model(MDL_CRATE, dyn_mat(-0.6f, 0, 0, 0.2f, 1));
  draw_model(MDL_CRATE, dyn_mat(-0.2f, 0.95f, 0.05f, -0.15f, 1));
  draw_model(MDL_CRATE_OPEN, dyn_mat(0.9f, 0, -0.2f, 0.4f, 1));
  for (int i = 0; i < 7; i++) {
    float z = -0.9f - i * 0.75f, x = 1.0f + sinf(i * 0.9f) * 0.25f + (i & 1) * 0.25f;
    if (t > 2.0f + i * 0.35f) draw_model(MDL_FOOTPRINT, dyn_mat(x, 0.01f, z, PI_F + 0.1f * (i & 1), 1));
  }
  /* rescued critters asleep in a coil of rope */
  for (int i = 0; i < 3; i++) {
    Cage *c = &CAGES[i];
    if (!(c->open && c->hop < 0)) continue;
    animator_play(&c->an, 0, false, true, 0.4f);
    draw_skinned(MDL_JACK, &c->an, dyn_mat(-1.9f + i * 0.45f, 0, 1.3f + (i & 1) * 0.2f, 0.6f + i, 0.8f));
  }
  rdpq_sync_pipe();
}
