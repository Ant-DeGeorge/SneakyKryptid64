/* Screens and HUD: splash, title, briefing, pause, suit breach, after-action bill, stinger. */
#include "game.h"

GameState gstate = ST_SPLASH;
static float stateT;
static int menuSel;
static sprite_t *SPR_PAW_ON, *SPR_PAW_OFF, *SPR_CRATE, *SPR_CRITTER, *SPR_ENERGY, *SPR_ANTLER, *SPR_LOGO;
static sprite_t *SPR_A, *SPR_B, *SPR_Z, *SPR_START, *SPR_C;
static rdpq_font_t *fBody, *fHud, *fBig, *fSmall;

/* style ids for every font */
enum { ST_WHITE, ST_GOLD, ST_CYAN, ST_RED, ST_GREEN, ST_GREY, ST_INK };

static void styles(rdpq_font_t *f) {
  color_t ol = RGBA32(0, 0, 0, 255);
  rdpq_font_style(f, ST_WHITE, &(rdpq_fontstyle_t){.color = RGBA32(0xff, 0xf4, 0xdc, 0xff), .outline_color = ol});
  rdpq_font_style(f, ST_GOLD, &(rdpq_fontstyle_t){.color = RGBA32(0xff, 0xc9, 0x3a, 0xff), .outline_color = ol});
  rdpq_font_style(f, ST_CYAN, &(rdpq_fontstyle_t){.color = RGBA32(0x8f, 0xe0, 0xff, 0xff), .outline_color = ol});
  rdpq_font_style(f, ST_RED, &(rdpq_fontstyle_t){.color = RGBA32(0xff, 0x5a, 0x4a, 0xff), .outline_color = ol});
  rdpq_font_style(f, ST_GREEN, &(rdpq_fontstyle_t){.color = RGBA32(0x5c, 0xff, 0x6a, 0xff), .outline_color = ol});
  rdpq_font_style(f, ST_GREY, &(rdpq_fontstyle_t){.color = RGBA32(0x9a, 0x94, 0x88, 0xff), .outline_color = ol});
  rdpq_font_style(f, ST_INK, &(rdpq_fontstyle_t){.color = RGBA32(0xf3, 0xe3, 0xc3, 0xff), .outline_color = ol});
}

void ui_init(void) {
  fBody = rdpq_font_load("rom:/body.font64");
  fSmall = rdpq_font_load("rom:/small.font64");
  fHud = rdpq_font_load("rom:/hud.font64");
  fBig = rdpq_font_load("rom:/big.font64");
  styles(fBody); styles(fHud); styles(fBig); styles(fSmall);
  rdpq_text_register_font(FONT_BODY, fBody);
  rdpq_text_register_font(FONT_HUD, fHud);
  rdpq_text_register_font(FONT_BIG, fBig);
  rdpq_text_register_font(FONT_SMALL, fSmall);
  SPR_PAW_ON = sprite_load("rom:/paw_on.sprite"); SPR_PAW_OFF = sprite_load("rom:/paw_off.sprite");
  SPR_CRATE = sprite_load("rom:/crate.sprite"); SPR_CRITTER = sprite_load("rom:/critter.sprite");
  SPR_ENERGY = sprite_load("rom:/energy.sprite"); SPR_ANTLER = sprite_load("rom:/antler.sprite");
  SPR_LOGO = sprite_load("rom:/logo.sprite");
  SPR_A = sprite_load("rom:/btn_a.sprite"); SPR_B = sprite_load("rom:/btn_b.sprite"); SPR_Z = sprite_load("rom:/btn_z.sprite");
  SPR_START = sprite_load("rom:/btn_start.sprite"); SPR_C = sprite_load("rom:/btn_c.sprite");
}

/* ---------------- 2D helpers ---------------- */
static void mode_2d(void) {
  rdpq_sync_pipe();
  rdpq_set_mode_standard();
  rdpq_mode_alphacompare(1);
  rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
}
static void blit(sprite_t *s, float x, float y) { rdpq_sprite_blit(s, x, y, NULL); }
static void rect(float x0, float y0, float x1, float y1, color_t c) {
  rdpq_sync_pipe();
  rdpq_set_mode_standard();
  rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
  rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
  rdpq_set_prim_color(c);
  rdpq_fill_rectangle(x0, y0, x1, y1);
}
static void panel(float x0, float y0, float x1, float y1) {
  rect(x0 - 3, y0 - 3, x1 + 5, y1 + 5, RGBA32(0, 0, 0, 230));
  rect(x0 - 2, y0 - 2, x1 + 2, y1 + 2, RGBA32(0x6a, 0x4a, 0x22, 255));
  rect(x0, y0, x1, y1, RGBA32(0x1b, 0x12, 0x08, 240));
}
static void fade(float a, color_t c) { if (a > 0.003f) { c.a = (uint8_t)(clampf(a, 0, 1) * 255); rect(0, 0, 320, 240, c); } }

#define TXT(font, style, x, y, ...) rdpq_text_printf(&(rdpq_textparms_t){.style_id = (style)}, font, x, y, __VA_ARGS__)
#define TXTC(font, style, y, ...) rdpq_text_printf(&(rdpq_textparms_t){.style_id = (style), .width = 320, .align = ALIGN_CENTER}, font, 0, y, __VA_ARGS__)
#define TXTW(font, style, x, y, w, ...) rdpq_text_printf(&(rdpq_textparms_t){.style_id = (style), .width = (w), .wrap = WRAP_WORD, .line_spacing = 3}, font, x, y, __VA_ARGS__)

/* ---------------- HUD ---------------- */
void ui_hud(void) {
  mode_2d();
  for (int i = 0; i < 4; i++) blit(i < R.hp ? SPR_PAW_ON : SPR_PAW_OFF, 18 + i * 18, 16);
  blit(SPR_CRATE, 236, 14);
  blit(SPR_CRITTER, 236, 33);
  /* energy */
  blit(SPR_ENERGY, 18, 206);
  float e = R.energy / 100.0f;
  rect(36, 209, 102, 219, RGBA32(0x2a, 0x2a, 0x33, 255));
  rect(38, 211, 100, 217, RGBA32(0x11, 0x11, 0x11, 255));
  rect(38, 211, 38 + 62 * e, 214, RGBA32(0x7f, 0xd0, 0xff, 255));
  rect(38, 214, 38 + 62 * e, 217, RGBA32(0x1f, 0x7f, 0xe0, 255));
  if (R.energy < 25 && ((int)(gtime * 6) & 1)) rect(38, 211, 100, 217, RGBA32(0xff, 0x5a, 0x4a, 90));

  rdpq_sync_pipe();
  TXT(FONT_HUD, ST_GOLD, 256, 29, "%d/3", R.crates);
  TXT(FONT_HUD, ST_WHITE, 256, 48, "%d", R.critters);
  if (R.open) TXT(FONT_HUD, ST_GREEN, 196, 220, "AIRLOCK: OPEN");
  else TXT(FONT_HUD, ST_RED, 186, 220, "AIRLOCK: LOCKED");

  /* boss bar */
  if (LES.mode >= LS_HUNT && LES.mode <= LS_STAGGER) {
    mode_2d();
    blit(SPR_ANTLER, 92, 14);
    rect(110, 18, 232, 28, RGBA32(0, 0, 0, 220));
    rect(112, 20, 230, 26, RGBA32(0x20, 0x10, 0x14, 255));
    float k = LES.hp / (float)LESHY_HP;
    rect(112, 20, 112 + 118 * k, 26, LES.flash > 0 ? RGBA32(0xff, 0xff, 0xff, 255) : RGBA32(0x9d, 0xff, 0x6a, 255));
    for (int i = 1; i < LESHY_HP; i++) rect(112 + 118.0f * i / LESHY_HP, 20, 113 + 118.0f * i / LESHY_HP, 26, RGBA32(0, 0, 0, 200));
    rdpq_sync_pipe();
    TXTC(FONT_SMALL, LES.mode == LS_STAGGER ? ST_CYAN : ST_WHITE, 40, LES.mode == LS_STAGGER ? "STUNNED! FLAIL IT (B)" : "THE LESHY");
  }

  /* messages */
  if (R.msgT > 0) TXTW(FONT_BODY, ST_WHITE, 24, 178, 272, "%s", R.msg);
  if (R.bannerT > 0) {
    float k = clampf((2.0f - R.bannerT) * 6, 0, 1);
    (void)k;
    TXTC(FONT_BIG, ST_GOLD, 92, "%s", R.banner);
  }
  /* first-crate prompt */
  if (R.t < 6 && R.crates == 0) TXTC(FONT_BODY, ST_INK, 66, R.t < 2.5f ? "" : "Find three gold crates.");
  if (R.hurtFlash > 0) fade(R.hurtFlash * 0.9f, RGBA32(0xc0, 0x10, 0x10, 0));
  if (R.t < 0.6f) fade(1 - R.t / 0.6f, RGBA32(0, 0, 0, 0));
  if (R.done) fade(R.extractT / 1.2f, RGBA32(0, 0, 0, 0));
}

/* ---------------- state machine ---------------- */
static int billN; static int billVals[10]; static char billNames[10][40]; static int billNet;
static float billShown;
static int bestNet = -1; static float bestTime = 0;
static const char *STINGER_TEXT;
static char stingerBuf[400];

static void build_bill(void) {
  billN = 0;
#define LINE(name, v) do { snprintf(billNames[billN], 40, "%s", name); billVals[billN++] = (v); } while (0)
  LINE("Gold crates recovered (3)", 4500);
  LINE("Contract completion (GOODWILL)", 500);
  if (R.t < 120) LINE("Fast extraction bonus", 1000);
  if (R.dmg == 0) LINE("Untouched bonus", 1500);
  if (R.leshyBeaten) LINE("Leshy driven off", 2000);
  if (R.critters) { char b[40]; snprintf(b, 40, "Critters relocated (%d)", R.critters); LINE(b, R.critters * 300); }
  if (R.kos) { char b[40]; snprintf(b, 40, "Goblin damage claims (%d)", R.kos); LINE(b, -R.kos * 150); }
  if (R.dmg - R.dunk > 0) { char b[40]; snprintf(b, 40, "Suit patching (%d)", R.dmg - R.dunk); LINE(b, -(R.dmg - R.dunk) * 350); }
  if (R.dunk) { char b[40]; snprintf(b, 40, "Coolant decon (%d)", R.dunk); LINE(b, -R.dunk * 250); }
  billNet = 0;
  for (int i = 0; i < billN; i++) billNet += billVals[i];
  billShown = 0;
}

void ui_enter(GameState s) {
  gstate = s; stateT = 0; menuSel = 0;
  switch (s) {
  case ST_TITLE: music(MUS_TITLE); world_new_run(); R.camYaw = 0.5f; audio_duck(false); break;
  case ST_BRIEF: break;
  case ST_PLAY: break;
  case ST_PAUSE: sfx(SFX_PAUSE); audio_duck(true); joypad_set_rumble_active(JOYPAD_PORT_1, false); break;
  case ST_FAIL: music(MUS_FAIL); joypad_set_rumble_active(JOYPAD_PORT_1, false); break;
  case ST_DEBRIEF:
    build_bill(); music(MUS_WIN);
    if (billNet > bestNet) bestNet = billNet;
    if (bestTime == 0 || R.t < bestTime) bestTime = R.t;
    break;
  case ST_STINGER: {
    music(MUS_BAY); audio_duck(true);
    int c = R.critters;
    snprintf(stingerBuf, sizeof stingerBuf, "BACK ABOARD THE TUG.\n\n%s%sGraul stacks the gold crates in the hold. He counts them.\n\nThree.\n\nOne lid is open.\n\nWet tracks lead away from it, deeper into the ship.",
             c == 0 ? "" : c == 1 ? "One critter is" : c == 2 ? "Two critters are" : "Three critters are",
             c ? " asleep in a coil of cargo rope.\n\n" : "");
    STINGER_TEXT = stingerBuf;
    break;
  }
  default: break;
  }
}

static void start_run(void) {
  world_new_run();
  R.camYaw = 0; R.lookUp = 0;
  music(MUS_BAY); audio_duck(false);
  banner("SALVAGE BAY 07", 2.2f);
  ui_enter(ST_PLAY);
}

void ui_state_update(float dt) {
  stateT += dt;
  bool confirm = IN.pa || IN.pstart, back = IN.pb;
  switch (gstate) {
  case ST_SPLASH:
    if (stateT > 5.2f || (stateT > 0.5f && confirm)) ui_enter(ST_TITLE);
    break;
  case ST_TITLE:
    R.t += dt; R.camYaw += dt * 0.12f;
    animator_play(&GRAUL, 0, false, true, 1); animator_update(&GRAUL, dt);
    for (int i = 0; i < GOBLIN_COUNT; i++) animator_update(&GOB[i].an, dt);
    animator_update(&LES.an, dt);
    for (int i = 0; i < 3; i++) animator_update(&CAGES[i].an, dt);
    R.camX = P.x + sinf(R.camYaw) * 9.5f; R.camZ = P.z + cosf(R.camYaw) * 9.5f; R.camY = 3.4f; R.lookUp = 1.7f;
    R.liftY = 0.5f + (sinf(R.t * 0.5f) * 0.5f + 0.5f) * 5.5f;
    fx_update(dt);
    if (stateT > 0.4f && confirm) { sfx(SFX_UI); ui_enter(ST_BRIEF); }
    break;
  case ST_BRIEF:
    R.t += dt; R.camYaw += dt * 0.12f;
    animator_update(&GRAUL, dt);
    R.camX = P.x + sinf(R.camYaw) * 9.5f; R.camZ = P.z + cosf(R.camYaw) * 9.5f; R.camY = 3.4f; R.lookUp = 1.7f;
    if (stateT > 0.3f && confirm) { sfx(SFX_UI); start_run(); }
    else if (back) { sfx(SFX_UIBACK); gstate = ST_TITLE; stateT = 1; }
    break;
  case ST_PLAY:
#ifdef AUTOPLAY
    bot_think(dt);
#endif
    if (IN.pstart && !R.done && R.hp > 0) { ui_enter(ST_PAUSE); break; }
    world_update(dt);
    if (R.hp <= 0) { R.extractT += dt; if (R.extractT > 1.3f) ui_enter(ST_FAIL); }
    if (R.done && R.extractT > 1.4f) ui_enter(ST_DEBRIEF);
    break;
  case ST_PAUSE:
    if (IN.pdu) { menuSel = (menuSel + 2) % 3; sfx(SFX_TICK); }
    if (IN.pdd) { menuSel = (menuSel + 1) % 3; sfx(SFX_TICK); }
    if (IN.pstart || back || (IN.pa && menuSel == 0)) { sfx(SFX_UI); gstate = ST_PLAY; audio_duck(false); }
    else if (IN.pa && menuSel == 1) { sfx(SFX_UI); start_run(); }
    else if (IN.pa && menuSel == 2) { sfx(SFX_UIBACK); ui_enter(ST_TITLE); }
    break;
  case ST_FAIL:
    if (stateT > 1.0f && confirm) { sfx(SFX_UI); start_run(); }
    else if (stateT > 1.0f && back) { sfx(SFX_UIBACK); ui_enter(ST_TITLE); }
    break;
  case ST_DEBRIEF: {
    float prev = billShown;
    billShown += dt / 0.3f;
    if ((int)billShown != (int)prev && (int)billShown <= billN + 1) sfx(SFX_TICK);
    if (confirm && billShown < billN + 2) billShown = billN + 2;
    else if (confirm && stateT > 1.0f) { sfx(SFX_UI); ui_enter(ST_STINGER); }
    break;
  }
  case ST_STINGER:
    for (int i = 0; i < 3; i++) animator_update(&CAGES[i].an, dt);
    if (stateT > 2 && confirm) {
      int len = strlen(STINGER_TEXT);
      if (stateT * 30 < len) stateT = len / 30.0f + 0.01f;
      else { sfx(SFX_UI); ui_enter(ST_TITLE); }
    }
    break;
  }
}

static void prompt(sprite_t *btn, float x, float y, const char *label) {
  mode_2d(); blit(btn, x, y);
  rdpq_sync_pipe();
  TXT(FONT_BODY, ST_WHITE, x + btn->width + 4, y + 10, "%s", label);
}

static void money(char *out, int v) {
  int a = v < 0 ? -v : v;
  if (a >= 1000) snprintf(out, 20, "%s%d,%03d cr", v < 0 ? "-" : "+", a / 1000, a % 1000);
  else snprintf(out, 20, "%s%d cr", v < 0 ? "-" : "+", a);
}

void ui_state_draw(void) {
  switch (gstate) {
  case ST_SPLASH: {
    rect(0, 0, 320, 240, RGBA32(0, 0, 0, 255));
    float a = stateT < 2.6f ? clampf(stateT / 0.6f, 0, 1) * clampf((2.6f - stateT) / 0.5f, 0, 1) : 0;
    float b = stateT >= 2.6f ? clampf((stateT - 2.6f) / 0.5f, 0, 1) * clampf((5.2f - stateT) / 0.5f, 0, 1) : 0;
    rdpq_sync_pipe();
    if (a > 0) {
      TXTC(FONT_HUD, ST_WHITE, 104, "REJECTED BY THE MACHINES");
      TXTC(FONT_BODY, ST_GREY, 128, "presents");
      fade(1 - a, RGBA32(0, 0, 0, 0));
    }
    if (b > 0) {
      rdpq_sync_pipe();
      TXTC(FONT_BODY, ST_GREY, 96, "A NINTENDO 64 DEMO");
      TXTC(FONT_BODY, ST_WHITE, 116, "Made with libdragon RDK");
      TXTC(FONT_BODY, ST_WHITE, 130, "and Tiny3D");
      fade(1 - b, RGBA32(0, 0, 0, 0));
    }
    break;
  }
  case ST_TITLE: {
    rect(0, 0, 320, 60, RGBA32(0x05, 0x08, 0x14, 120));
    mode_2d();
    float bob = sinf(gtime * 1.6f) * 2;
    blit(SPR_LOGO, 16, 14 + bob);
    rdpq_sync_pipe();
    TXTC(FONT_HUD, ST_CYAN, 140, "SALVAGE BAY 07");
    if (((int)(gtime * 2)) & 1) TXTC(FONT_HUD, ST_WHITE, 186, "PRESS START");
    TXTC(FONT_SMALL, ST_GREY, 228, "(C) 2026 REJECTED BY THE MACHINES");
    if (bestNet >= 0) TXTC(FONT_SMALL, ST_GOLD, 208, "BEST PAYOUT %d cr   BEST TIME %d:%02d", bestNet, (int)bestTime / 60, (int)bestTime % 60);
    fade(1 - stateT / 0.8f, RGBA32(0, 0, 0, 0));
    break;
  }
  case ST_BRIEF: {
    rect(0, 0, 320, 240, RGBA32(0x05, 0x08, 0x14, 120));
    panel(18, 14, 302, 226);
    rdpq_sync_pipe();
    TXT(FONT_HUD, ST_GOLD, 28, 34, "CONTRACT: SALVAGE BAY 07");
    TXT(FONT_BODY, ST_CYAN, 28, 50, "CLIENT:^06 GOODWILL   ^02PAY:^06 4,500 cr");
    TXTW(FONT_BODY, ST_INK, 28, 66, 266, "A freight outpost on the edge of mapped space went quiet. Recover ^01three gold crates^06 and get back through the airlock. Do not open the cargo.");
    TXTW(FONT_BODY, ST_GREY, 28, 118, 266, "Goblins have caged some critters out there. Not in the contract. Graul says he's freeing them anyway.");
    mode_2d();
    float y = 158;
    blit(SPR_A, 28, y); blit(SPR_B, 100, y); blit(SPR_Z, 172, y); blit(SPR_C, 236, y);
    rdpq_sync_pipe();
    TXT(FONT_SMALL, ST_WHITE, 44, y + 10, "JUMP"); TXT(FONT_SMALL, ST_WHITE, 116, y + 10, "FLAIL");
    TXT(FONT_SMALL, ST_WHITE, 188, y + 10, "BLAST"); TXT(FONT_SMALL, ST_WHITE, 252, y + 10, "CAMERA");
    TXTW(FONT_SMALL, ST_GREY, 28, y + 26, 266, "Blast a goblin to stun it, then flail it. R re-centres the camera. Hold A to jump higher.");
    if (((int)(gtime * 2)) & 1) prompt(SPR_A, 214, 204, "DEPLOY");
    break;
  }
  case ST_PLAY: ui_hud(); break;
  case ST_PAUSE: {
    ui_hud();
    rect(0, 0, 320, 240, RGBA32(0, 0, 0, 150));
    rdpq_sync_pipe();
    TXTC(FONT_BIG, ST_GOLD, 64, "PAUSED");
    static const char *items[3] = {"RESUME", "RESTART CONTRACT", "QUIT TO TITLE"};
    for (int i = 0; i < 3; i++) TXTC(FONT_HUD, i == menuSel ? ST_GOLD : ST_GREY, 104 + i * 22, "%s%s%s", i == menuSel ? "> " : "", items[i], i == menuSel ? " <" : "");
    TXTC(FONT_BODY, ST_CYAN, 186, R.crates < 3 ? "OBJECTIVE: %d GOLD CRATE%s LEFT" : "OBJECTIVE: REACH THE AIRLOCK", 3 - R.crates, 3 - R.crates == 1 ? "" : "S");
    TXTC(FONT_SMALL, ST_GREY, 204, "CRITTERS FREED %d/3    TIME %d:%02d", R.critters, (int)R.t / 60, (int)R.t % 60);
    break;
  }
  case ST_FAIL: {
    rect(0, 0, 320, 240, RGBA32(0x30, 0, 0, (uint8_t)(clampf(stateT * 2, 0, 1) * 170)));
    rdpq_sync_pipe();
    TXTC(FONT_BIG, ST_RED, 96, "SUIT BREACH");
    TXTC(FONT_BODY, ST_INK, 122, "Graul limps back to the tug empty-handed.");
    if (stateT > 1.0f) { prompt(SPR_A, 96, 150, "RETRY"); prompt(SPR_B, 180, 150, "TITLE"); }
    break;
  }
  case ST_DEBRIEF: {
    rect(0, 0, 320, 240, RGBA32(0x05, 0x08, 0x14, 255));
    panel(22, 14, 298, 226);
    rdpq_sync_pipe();
    TXT(FONT_HUD, ST_GOLD, 32, 34, "AFTER-ACTION BILL");
    TXT(FONT_SMALL, ST_GREY, 214, 32, "TIME %d:%02d", (int)R.t / 60, (int)R.t % 60);
    int shown = (int)billShown;
    for (int i = 0; i < billN && i < shown; i++) {
      char m[20]; money(m, billVals[i]);
      TXT(FONT_SMALL, ST_INK, 32, 52 + i * 13, "%s", billNames[i]);
      rdpq_text_printf(&(rdpq_textparms_t){.style_id = billVals[i] < 0 ? ST_RED : ST_GREEN, .width = 256, .align = ALIGN_RIGHT}, FONT_SMALL, 32, 52 + i * 13, "%s", m);
    }
    if (shown > billN) {
      float y = 56 + billN * 13;
      rect(32, y - 2, 288, y - 1, RGBA32(0x6a, 0x4a, 0x22, 255));
      rdpq_sync_pipe();
      TXT(FONT_HUD, ST_GOLD, 32, y + 16, "NET");
      int a = billNet < 0 ? -billNet : billNet;
      rdpq_text_printf(&(rdpq_textparms_t){.style_id = ST_GOLD, .width = 256, .align = ALIGN_RIGHT}, FONT_HUD, 32, y + 16, "%s%d,%03d cr", billNet < 0 ? "-" : "", a / 1000, a % 1000);
    }
    if (shown > billN + 1) {
      TXTW(FONT_SMALL, ST_CYAN, 32, 190, 256, "Manifest check: all three crates are consigned to GOODWILL. Origin stamp: Survey Lot 7. Contents: unlisted.");
      if (((int)(gtime * 2)) & 1) prompt(SPR_A, 196, 210, "BACK ABOARD");
    }
    fade(1 - stateT / 0.5f, RGBA32(0, 0, 0, 0));
    break;
  }
  case ST_STINGER: {
    rect(0, 0, 320, 142, RGBA32(0, 0, 0, 170));
    int n = (int)((stateT - 1.0f) * 30);
    if (n > 0) {
      static float lastTick;
      int len = strlen(STINGER_TEXT);
      if (n < len && gtime - lastTick > 0.12f && STINGER_TEXT[n] != ' ' && STINGER_TEXT[n] != '\n') { sfx(SFX_TICK); lastTick = gtime; }
      rdpq_sync_pipe();
      rdpq_text_printf(&(rdpq_textparms_t){.style_id = ST_INK, .width = 296, .wrap = WRAP_WORD, .line_spacing = 2, .max_chars = n}, FONT_SMALL, 12, 16, "%s", STINGER_TEXT);
      if (n > len + 20) {
        TXTC(FONT_HUD, ST_GOLD, 206, "CONTRACT 02: COMING SOON");
        if (((int)(gtime * 2)) & 1) TXTC(FONT_SMALL, ST_WHITE, 226, "PRESS START");
      }
    }
    fade(1 - stateT / 1.0f, RGBA32(0, 0, 0, 0));
    break;
  }
  }
}
