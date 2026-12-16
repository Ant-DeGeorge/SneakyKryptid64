/* Animation cross-fading, audio and controller input. */
#include "game.h"

/* ================= Animator ================= */
void animator_init(Animator *a, T3DModel *m, const char *const *names, int n) {
  memset(a, 0, sizeof(*a));
  a->model = m;
  a->skel = t3d_skeleton_create_buffered(m, FB_COUNT);
  a->skelB = t3d_skeleton_clone(&a->skel, false);
  a->count = n; a->cur = -1; a->prev = -1; a->blendTime = 0.14f;
  for (int i = 0; i < n; i++) {
    a->anim[i] = t3d_anim_create(m, names[i]);
    t3d_anim_set_playing(&a->anim[i], false);
  }
}

void animator_play(Animator *a, int idx, bool restart, bool loop, float speed) {
  if (idx < 0 || idx >= a->count) return;
  T3DAnim *n = &a->anim[idx];
  t3d_anim_set_speed(n, speed);
  if (idx == a->cur && !restart) return;
  if (a->cur >= 0 && a->cur != idx) {
    a->prev = a->cur;
    t3d_anim_attach(&a->anim[a->prev], &a->skelB);
    a->blend = 1.0f;
  }
  a->cur = idx;
  t3d_anim_attach(n, &a->skel);
  t3d_anim_set_looping(n, loop);
  t3d_anim_set_time(n, 0.0f);
  t3d_anim_set_playing(n, true);
}

/* Clips are sampled in steps of at most 1/60 s. At the 30 FPS frame lock a single 1/30 s step
   can jump past a short clip's last keyframe, and Tiny3D then interpolates over a zero-length
   span (FPU divide-by-zero). Two half steps keep it on its normal path. */
static void anim_step(T3DAnim *an, float dt) {
  while (dt > 1.0f / 60 + 1e-4f) { t3d_anim_update(an, 1.0f / 60); dt -= 1.0f / 60; }
  t3d_anim_update(an, dt);
}

void animator_update(Animator *a, float dt) {
  if (a->cur >= 0) anim_step(&a->anim[a->cur], dt);
  if (a->blend > 0.0f && a->prev >= 0) {
    anim_step(&a->anim[a->prev], dt);
    t3d_skeleton_blend(&a->skel, &a->skel, &a->skelB, a->blend);
    a->blend -= dt / a->blendTime;
  }
  t3d_skeleton_update(&a->skel);
}

bool animator_done(Animator *a) { return a->cur < 0 || !t3d_anim_is_playing(&a->anim[a->cur]); }

const T3DMat4FP *animator_bone(Animator *a, int bone) {
  const T3DSkeleton *s = &a->skel;
  int count = s->skeletonRef->boneCount;
  return s->boneMatricesFP + (s->bufferCount > 1 ? s->currentBufferIdx * count : 0) + bone;
}

/* ================= Audio ================= */
static const char *SFX_FILES[SFX_COUNT] = {
  "jump", "land", "flail", "clang", "zap", "stun", "gob", "gob2", "ko", "crate",
  "critter", "cage", "hurt", "splash", "siren", "open", "roar", "ui", "uiback",
  "tick", "powerdown", "step", "bossdown", "pause"
};
static const char *MUS_FILES[MUS_COUNT] = { "title", "bay", "chase", "win", "fail" };
static wav64_t *SFXW[SFX_COUNT];
static wav64_t *MUSW[MUS_COUNT];
static int musCur = MUS_NONE, musNext = MUS_NONE;
static float musVol = 0.55f, musFade = 1.0f, duck = 1.0f, duckTarget = 1.0f;
static int sfxCh = 1;
#define MUS_CH 0
#define SFX_FIRST 2
#define SFX_LAST 7

void audio_setup(void) {
  audio_init(32000, 4);
  mixer_init(8);
  char path[48];
  for (int i = 0; i < SFX_COUNT; i++) {
    snprintf(path, sizeof path, "rom:/sfx_%s.wav64", SFX_FILES[i]);
    SFXW[i] = wav64_load(path, &(wav64_loadparms_t){ .streaming_mode = WAV64_STREAMING_NONE });
  }
  for (int i = 0; i < MUS_COUNT; i++) {
    snprintf(path, sizeof path, "rom:/mus_%s.wav64", MUS_FILES[i]);
    MUSW[i] = wav64_load(path, &(wav64_loadparms_t){ .streaming_mode = WAV64_STREAMING_FULL });
    wav64_set_loop(MUSW[i], i != MUS_WIN && i != MUS_FAIL);
  }
  sfxCh = SFX_FIRST;
}

void sfx(int id) {
  if (id < 0 || id >= SFX_COUNT || !SFXW[id]) return;
  wav64_play(SFXW[id], sfxCh);
  mixer_ch_set_vol(sfxCh, 0.8f, 0.8f);
  if (++sfxCh > SFX_LAST) sfxCh = SFX_FIRST;
}

/* simple stereo pan + distance attenuation relative to the camera */
void sfx_at(int id, float x, float z) {
  if (id < 0 || id >= SFX_COUNT || !SFXW[id]) return;
  float dx = x - R.camX, dz = z - R.camZ, d = hyp2(dx, dz);
  float vol = clampf(1.2f - d / 26.0f, 0.15f, 1.0f) * 0.8f;
  /* camera right vector: (cos yaw, -sin yaw) */
  float side = d > 0.01f ? (dx * cosf(R.camYaw) - dz * sinf(R.camYaw)) / d : 0;
  float l = vol * clampf(1.0f - side * 0.6f, 0.2f, 1.0f), r = vol * clampf(1.0f + side * 0.6f, 0.2f, 1.0f);
  wav64_play(SFXW[id], sfxCh);
  mixer_ch_set_vol(sfxCh, l, r);
  if (++sfxCh > SFX_LAST) sfxCh = SFX_FIRST;
}

void music(int id) {
  if (id == musCur && mixer_ch_playing(MUS_CH)) return;
  if (musCur == MUS_NONE || !mixer_ch_playing(MUS_CH)) {
    mixer_ch_stop(MUS_CH);
    musCur = id; musNext = MUS_NONE; musFade = 1.0f;
    if (id != MUS_NONE) wav64_play(MUSW[id], MUS_CH);
  } else {
    musNext = id; /* fade the current one out first */
    if (musFade > 0.99f) musFade = 0.999f;
  }
}

void audio_duck(bool on) { duckTarget = on ? 0.35f : 1.0f; }

void audio_tick(void) {
  if (musNext != MUS_NONE || musFade < 0.999f) {
    musFade -= 1.0f / 20.0f;
    if (musFade <= 0) {
      mixer_ch_stop(MUS_CH);
      musCur = musNext; musNext = MUS_NONE; musFade = 1.0f;
      if (musCur != MUS_NONE) wav64_play(MUSW[musCur], MUS_CH);
    }
  }
  duck += (duckTarget - duck) * 0.15f;
  float v = musVol * clampf(musFade, 0, 1) * duck;
  mixer_ch_set_vol(MUS_CH, v, v);
  mixer_try_play();
}

/* ================= Input ================= */
Input IN;
void input_poll(void) {
  joypad_poll();
  joypad_inputs_t in = joypad_get_inputs(JOYPAD_PORT_1);
  joypad_buttons_t p = joypad_get_buttons_pressed(JOYPAD_PORT_1);
  Input o = {0};
  float sx = in.stick_x / 80.0f, sy = in.stick_y / 80.0f;
  float m = hyp2(sx, sy);
  if (m < 0.12f) { sx = sy = 0; }               /* dead zone */
  else if (m > 1.0f) { sx /= m; sy /= m; }
  o.sx = sx; o.sy = sy;
  o.a = in.btn.a; o.b = in.btn.b; o.z = in.btn.z; o.start = in.btn.start; o.l = in.btn.l; o.r = in.btn.r;
  o.cl = in.btn.c_left; o.cr = in.btn.c_right; o.cu = in.btn.c_up; o.cd = in.btn.c_down;
  o.du = in.btn.d_up; o.dd = in.btn.d_down;
  o.pa = p.a; o.pb = p.b; o.pz = p.z; o.pstart = p.start; o.pl = p.l; o.pr = p.r;
  o.pcu = p.c_up; o.pcd = p.c_down; o.pdu = p.d_up; o.pdd = p.d_down;
  o.holdA = o.a;
  /* menus also accept the stick as a d-pad */
  static int stickLatch = 0;
  int dir = sy > 0.6f ? 1 : sy < -0.6f ? -1 : 0;
  if (dir != stickLatch && dir != 0) { if (dir > 0) o.pdu = true; else o.pdd = true; }
  stickLatch = dir;
  IN = o;
}
