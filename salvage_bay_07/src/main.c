/* Sneaky Kryptid 64: Salvage Bay 07 - playable N64 demo.
 * libdragon (RDK preview) + Tiny3D. See README.md for building and controls.
 */
#include "game.h"

float gtime;

int main(void) {
  debug_init_isviewer();
  debug_init_usblog();
  asset_init_compression(2);
  dfs_init(DFS_DEFAULT_LOCATION);
  display_init(RESOLUTION_320x240, DEPTH_16_BPP, FB_COUNT, GAMMA_NONE, FILTERS_RESAMPLE_ANTIALIAS_DEDITHER);
  display_set_fps_limit(30);   /* locked 30, like most N64 3D action games */
  rdpq_init();
  joypad_init();
  t3d_init((T3DInitParams){});
  tpx_init((TPXInitParams){});
  audio_setup();
  render_init();
  ui_init();
  srand(getentropy32());
  world_new_run();
  gstate = ST_SPLASH;
  debugf("SK64 Salvage Bay 07 boot\n");

  float fpsAcc = 0; int fpsN = 0; float fps = 0;
#ifdef AUTOPLAY
  float autoT = 0; GameState lastState = ST_SPLASH;
#endif
  for (;;) {
    float dt = display_get_delta_time();
    if (dt > 1.0f / 15) dt = 1.0f / 15;   /* never simulate more than a 15 fps step */
    gtime += dt;
    FRAME = (FRAME + 1) % FB_COUNT;
    input_poll();
#ifdef AUTOPLAY
    autoT += dt;
    #ifdef TRAILER
    float holdT = gstate == ST_TITLE ? 9.0f : gstate == ST_BRIEF ? 4.0f : gstate == ST_STINGER ? 14.0f : 3.0f;
#else
    float holdT = 1.6f;
#endif
    if (gstate != ST_PLAY && gstate != ST_SPLASH && autoT > holdT) { IN.pa = true; autoT = 0; }
    if (gstate == ST_SPLASH && autoT > 1.0f) { IN.pstart = true; autoT = 0; }
    if (gstate != lastState) { debugf("STATE %d -> %d t=%.1f crates=%d order=%d,%d,%d hp=%d dunk=%d critters=%d kos=%d leshy=%d\n", lastState, gstate, R.t, R.crates, R.order[0], R.order[1], R.order[2], R.hp, R.dunk, R.critters, R.kos, R.leshyBeaten); lastState = gstate; }
#endif
#ifdef SHOW_FPS
    uint32_t tk0 = get_ticks();
#endif
    ui_state_update(dt);
    audio_tick();
#ifdef SHOW_FPS
    uint32_t tk1 = get_ticks();
#endif

    if (gstate == ST_STINGER) render_stinger_scene(gtime);
    else if (gstate == ST_SPLASH || gstate == ST_DEBRIEF) {
      rdpq_attach(display_get(), NULL);
      rdpq_set_mode_fill(RGBA32(0, 0, 0, 255)); rdpq_fill_rectangle(0, 0, 320, 240);
    } else render_world(gstate == ST_PAUSE ? 0 : dt, gstate == ST_PLAY);
#if defined(PERF) && (PERF & 8)
    if (gstate != ST_PLAY) ui_state_draw();
#else
    ui_state_draw();
#endif

#ifdef SHOW_FPS
    fpsAcc += dt; fpsN++;
    if (fpsAcc > 0.5f) { fps = fpsN / fpsAcc; fpsAcc = 0; fpsN = 0; debugf("FPS %.1f state=%d\n", fps, gstate); }
    rdpq_sync_pipe();
    rdpq_text_printf(&(rdpq_textparms_t){.style_id = 0}, FONT_SMALL, 140, 236, "%.0f FPS", fps);
#else
    (void)fpsAcc; (void)fpsN; (void)fps;
#endif
    rdpq_detach_show();
#ifdef SHOW_FPS
    { static float aU, aR, aG, aW; static int an; extern uint32_t PERF_WAIT_US; aW += PERF_WAIT_US / 1000.0f; PERF_WAIT_US = 0;
      uint32_t tk2 = get_ticks();
#ifdef PERF_TIMING
      rspq_wait();
#endif
      uint32_t tk3 = get_ticks();
      aU += TICKS_TO_US(tk1 - tk0) / 1000.0f; aR += TICKS_TO_US(tk2 - tk1) / 1000.0f; aG += TICKS_TO_US(tk3 - tk2) / 1000.0f;
      if (++an == 30) { debugf("MS update %.2f build %.2f (fb-wait %.2f) gpu-tail %.2f\n", aU / an, aR / an, aW / an, aG / an); aU = aR = aG = aW = 0; an = 0; } }
#endif
  }
}
