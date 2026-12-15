#include "mesh.h"
#include <math.h>

#define MB_MAX_VERTS 1024
#define CHUNK 66 // must be <= 70 (T3D vertex cache) and a multiple of 6

static float vpos[MB_MAX_VERTS][3];
static float vnrm[MB_MAX_VERTS][3];
static uint32_t vcol[MB_MAX_VERTS];
static int vc;

skmesh_t M_SHIP, M_SAUCER, M_ELITE, M_SHOT, M_ORB, M_BIGORB, M_SHARD, M_RING,
       M_KRAKEN, M_TENTACLE;

static v3 V(float x, float y, float z) { return (v3){x, y, z}; }
static v3 sub(v3 a, v3 b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
static v3 cross(v3 a, v3 b) { return V(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x); }
static float dot(v3 a, v3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }

void mb_begin(void) { vc = 0; }

static void push_vert(v3 p, v3 n, uint32_t c) {
  assertf(vc < MB_MAX_VERTS, "mesh too big");
  vpos[vc][0] = p.x; vpos[vc][1] = p.y; vpos[vc][2] = p.z;
  vnrm[vc][0] = n.x; vnrm[vc][1] = n.y; vnrm[vc][2] = n.z;
  vcol[vc] = c;
  vc++;
}

static void tri_raw(v3 a, v3 b, v3 c, uint32_t rgba) {
  v3 n = cross(sub(b, a), sub(c, a));
  float l = sqrtf(dot(n, n));
  if (l < 1e-6f) return;
  n = V(n.x / l, n.y / l, n.z / l);
  push_vert(a, n, rgba); push_vert(b, n, rgba); push_vert(c, n, rgba);
}

void mb_tri(v3 a, v3 b, v3 c, uint32_t rgba, v3 inside) {
  v3 n = cross(sub(b, a), sub(c, a));
  v3 mid = V((a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3);
  // Counter-clockwise winding faces outward; swap if the normal points inside.
  if (dot(n, sub(mid, inside)) < 0) { v3 t = b; b = c; c = t; }
  tri_raw(a, b, c, rgba);
}

void mb_quad(v3 a, v3 b, v3 c, v3 d, uint32_t rgba, v3 inside) {
  mb_tri(a, b, c, rgba, inside);
  mb_tri(a, c, d, rgba, inside);
}

void mb_tri2(v3 a, v3 b, v3 c, uint32_t rgba) {
  tri_raw(a, b, c, rgba);
  tri_raw(a, c, b, rgba);
}

skmesh_t mb_end(float scale) {
  skmesh_t m = {0};
  m.vcount = vc;
  int pairs = (vc + 1) / 2;
  m.verts = malloc_uncached(sizeof(T3DVertPacked) * pairs);
  memset(m.verts, 0, sizeof(T3DVertPacked) * pairs);
  for (int i = 0; i < vc; i++) {
    int16_t *pos = t3d_vertbuffer_get_pos(m.verts, i);
    for (int k = 0; k < 3; k++) pos[k] = (int16_t)lrintf(vpos[i][k] * scale);
    *t3d_vertbuffer_get_norm(m.verts, i) = t3d_vert_pack_normal(&(T3DVec3){{vnrm[i][0], vnrm[i][1], vnrm[i][2]}});
    *t3d_vertbuffer_get_color(m.verts, i) = vcol[i];
  }

  rspq_block_begin();
  for (int start = 0; start < vc; start += CHUNK) {
    int n = vc - start;
    if (n > CHUNK) n = CHUNK;
    int load = (n + 1) & ~1;
    t3d_vert_load(&m.verts[start / 2], 0, load);
    for (int i = 0; i + 2 < n; i += 3) t3d_tri_draw(i, i + 1, i + 2);
    t3d_tri_sync();
  }
  m.block = rspq_block_end();
  return m;
}

void mesh_draw(const skmesh_t *m) { rspq_block_run(m->block); }

// ---------------------------------------------------------------------------
// Models. Units: model space, scaled by 'scale' into int16 vertex positions.
// The game draws them with a matrix scale of 1/MODEL_SCALE.
// Forward is -Z, up is +Y.
// ---------------------------------------------------------------------------
#define S 16.0f // fixed-point headroom for small models

static void bipyramid(v3 c, float r, float top, float bot, int sides, float rot,
                      uint32_t colTop, uint32_t colBot) {
  for (int i = 0; i < sides; i++) {
    float a0 = rot + (float)i / sides * 6.2831853f, a1 = rot + (float)(i + 1) / sides * 6.2831853f;
    v3 p0 = V(c.x + cosf(a0) * r, c.y, c.z + sinf(a0) * r);
    v3 p1 = V(c.x + cosf(a1) * r, c.y, c.z + sinf(a1) * r);
    if (top != 0) mb_tri(p0, p1, V(c.x, c.y + top, c.z), colTop, c);
    if (bot != 0) mb_tri(p0, p1, V(c.x, c.y - bot, c.z), colBot, c);
  }
}

static void build_ship(void) {
  const uint32_t PURP = 0x7A3CC8FF, PURP_D = 0x4A2280FF, CYAN = 0x3FF0F8FF,
                 RED = 0xE0304AFF, ORNG = 0xFFA030FF, SILV = 0xA8B8DCFF;
  v3 in = V(0, 0, 0);
  mb_begin();
  // Fuselage: stretched octahedron, nose at -Z.
  v3 nose = V(0, 0, -14), tail = V(0, 0.5f, 8);
  v3 r = V(4, 0, -1), l = V(-4, 0, -1), t = V(0, 3, -1), b = V(0, -2.5f, -1);
  mb_tri(nose, r, t, PURP, in); mb_tri(nose, t, l, PURP, in);
  mb_tri(nose, l, b, PURP_D, in); mb_tri(nose, b, r, PURP_D, in);
  mb_tri(tail, r, t, PURP, in); mb_tri(tail, t, l, PURP, in);
  mb_tri(tail, l, b, PURP_D, in); mb_tri(tail, b, r, PURP_D, in);
  // Cockpit canopy.
  v3 cin = V(0, 1.5f, -3);
  v3 apex = V(0, 4.3f, -2.5f);
  v3 c0 = V(-1.6f, 2.2f, -6), c1 = V(1.6f, 2.2f, -6), c2 = V(1.6f, 2.6f, 0.5f), c3 = V(-1.6f, 2.6f, 0.5f);
  mb_tri(c0, c1, apex, CYAN, cin); mb_tri(c1, c2, apex, CYAN, cin);
  mb_tri(c2, c3, apex, CYAN, cin); mb_tri(c3, c0, apex, CYAN, cin);
  // Swept wings (top and bottom faces) with claw tips.
  for (int s = -1; s <= 1; s += 2) {
    v3 rf = V(3.0f * s, 0, -3), rb = V(3.0f * s, 0, 6), tip = V(14.0f * s, -1.5f, 8);
    v3 top = V(5.0f * s, 0.9f, 3);
    v3 below = V(6.0f * s, -6, 3), above = V(6.0f * s, 6, 3);
    mb_tri(rf, tip, top, SILV, below); mb_tri(top, tip, rb, SILV, below);
    mb_tri(rf, rb, tip, PURP_D, above);
    // Claw spike at the wingtip.
    v3 cl = V(15.5f * s, -1.0f, 2.5f);
    mb_tri2(tip, cl, V(13.0f * s, -1.2f, 5.5f), RED);
    // Engine pods.
    bipyramid(V(3.2f * s, -0.6f, 7.5f), 1.3f, 0.0f, 0.0f, 4, 0, ORNG, ORNG);
    mb_tri2(V(2.0f * s, -0.6f, 8.6f), V(4.4f * s, -0.6f, 8.6f), V(3.2f * s, 0.8f, 8.6f), ORNG);
  }
  // Tail fin.
  mb_tri2(V(0, 1.5f, 3), V(0, 1.5f, 8), V(0, 6.5f, 9.5f), RED);
  M_SHIP = mb_end(S);
}

static void build_saucer(skmesh_t *out, uint32_t hull, uint32_t under, uint32_t dome) {
  mb_begin();
  bipyramid(V(0, 0, 0), 10, 2.5f, 3.0f, 10, 0, hull, under);
  bipyramid(V(0, 2.2f, 0), 4.0f, 4.5f, 0, 8, 0.3f, dome, dome);
  // Glowing rim lights.
  for (int i = 0; i < 6; i++) {
    float a = i / 6.0f * 6.2831853f;
    v3 p = V(cosf(a) * 10.4f, 0, sinf(a) * 10.4f);
    bipyramid(p, 1.0f, 1.0f, 1.0f, 4, 0, 0xFFF060FF, 0xFFF060FF);
  }
  *out = mb_end(S);
}

static void build_small(void) {
  // Laser bolt: long diamond.
  mb_begin();
  v3 in = V(0, 0, 0);
  v3 f = V(0, 0, -5), bk = V(0, 0, 5), a = V(0.9f, 0, 0), b = V(0, 0.9f, 0), c = V(-0.9f, 0, 0), d = V(0, -0.9f, 0);
  mb_tri(f, a, b, 0x9FFFFFFF, in); mb_tri(f, b, c, 0x9FFFFFFF, in);
  mb_tri(f, c, d, 0x9FFFFFFF, in); mb_tri(f, d, a, 0x9FFFFFFF, in);
  mb_tri(bk, a, b, 0x3FC0F8FF, in); mb_tri(bk, b, c, 0x3FC0F8FF, in);
  mb_tri(bk, c, d, 0x3FC0F8FF, in); mb_tri(bk, d, a, 0x3FC0F8FF, in);
  M_SHOT = mb_end(S);

  // Enemy orb: octahedron-ish (radius 1, scaled at draw time).
  mb_begin();
  bipyramid(V(0, 0, 0), 1.0f, 1.0f, 1.0f, 6, 0, 0x7CFF5CFF, 0x2FB040FF);
  M_ORB = mb_end(S * 8);
  mb_begin();
  bipyramid(V(0, 0, 0), 1.0f, 1.0f, 1.0f, 6, 0, 0xFF5CE0FF, 0xA02090FF);
  M_BIGORB = mb_end(S * 8);

  // Debris shard.
  mb_begin();
  v3 p0 = V(0, 1.5f, 0), p1 = V(1.3f, -0.8f, 0.6f), p2 = V(-1.3f, -0.8f, 0.6f), p3 = V(0, -0.5f, -1.4f);
  v3 sc = V(0, -0.15f, 0);
  mb_tri(p0, p1, p2, 0xFFC040FF, sc); mb_tri(p0, p2, p3, 0xFF6020FF, sc);
  mb_tri(p0, p3, p1, 0xFFE080FF, sc); mb_tri(p1, p3, p2, 0xC03010FF, sc);
  M_SHARD = mb_end(S * 4);

  // Space-lane ring: flat octagonal band, double sided.
  mb_begin();
  for (int i = 0; i < 8; i++) {
    float a0 = (i + 0.5f) / 8 * 6.2831853f, a1 = (i + 1.5f) / 8 * 6.2831853f;
    float ri = 1.0f, ro = 1.08f;
    v3 i0 = V(cosf(a0) * ri, sinf(a0) * ri, 0), i1 = V(cosf(a1) * ri, sinf(a1) * ri, 0);
    v3 o0 = V(cosf(a0) * ro, sinf(a0) * ro, 0), o1 = V(cosf(a1) * ro, sinf(a1) * ro, 0);
    uint32_t col = (i & 1) ? 0x6A2CB0FF : 0x3FB8D8FF;
    mb_tri2(i0, o0, o1, col); mb_tri2(i0, o1, i1, col);
  }
  M_RING = mb_end(S * 16);
}

static void build_kraken(void) {
  const uint32_t MANTLE = 0x8A1E5AFF, MANTLE_D = 0x5A0E3AFF, SPOT = 0xC84090FF, EYE = 0xFFE040FF, PUPIL = 0x101010FF;
  mb_begin();
  v3 in = V(0, 10, 0);
  int n = 10;
  for (int i = 0; i < n; i++) {
    float a0 = i / (float)n * 6.2831853f, a1 = (i + 1) / (float)n * 6.2831853f;
    v3 b0 = V(cosf(a0) * 20, 0, sinf(a0) * 20), b1 = V(cosf(a1) * 20, 0, sinf(a1) * 20);
    v3 m0 = V(cosf(a0) * 17, 16, sinf(a0) * 17), m1 = V(cosf(a1) * 17, 16, sinf(a1) * 17);
    uint32_t c = (i & 1) ? MANTLE : SPOT;
    mb_quad(b0, b1, m1, m0, c, in);
    mb_tri(m0, m1, V(0, 36, -6), MANTLE, in);           // swept-back crown
    mb_tri(b0, b1, V(0, -9, 0), MANTLE_D, in);           // underside / beak
  }
  // Eyes on the +Z face (towards the player).
  for (int s = -1; s <= 1; s += 2) {
    v3 c = V(8.0f * s, 6, 18.5f);
    v3 ein = V(8.0f * s, 6, 14);
    v3 e0 = V(c.x - 4, c.y, c.z), e1 = V(c.x, c.y + 3.5f, c.z), e2 = V(c.x + 4, c.y, c.z), e3 = V(c.x, c.y - 3.5f, c.z);
    v3 tip = V(c.x, c.y, c.z + 2.5f);
    mb_tri(e0, e1, tip, EYE, ein); mb_tri(e1, e2, tip, EYE, ein);
    mb_tri(e2, e3, tip, EYE, ein); mb_tri(e3, e0, tip, EYE, ein);
    mb_tri2(V(c.x - 0.8f, c.y + 2.5f, c.z + 2.6f), V(c.x + 0.8f, c.y + 2.5f, c.z + 2.6f), V(c.x, c.y - 2.5f, c.z + 2.6f), PUPIL);
  }
  M_KRAKEN = mb_end(S / 2);

  // Tentacle: tapered square prism hanging along -Y from the origin.
  mb_begin();
  float seg[4][2] = {{0, 4.0f}, {-14, 3.0f}, {-28, 1.8f}, {-40, 0.6f}};
  for (int k = 0; k < 3; k++) {
    float y0 = seg[k][0], r0 = seg[k][1], y1 = seg[k + 1][0], r1 = seg[k + 1][1];
    v3 cin = V(0, (y0 + y1) / 2, 0);
    for (int i = 0; i < 4; i++) {
      float a0 = i * 1.5707963f + 0.785f, a1 = (i + 1) * 1.5707963f + 0.785f;
      v3 p0 = V(cosf(a0) * r0, y0, sinf(a0) * r0), p1 = V(cosf(a1) * r0, y0, sinf(a1) * r0);
      v3 q0 = V(cosf(a0) * r1, y1, sinf(a0) * r1), q1 = V(cosf(a1) * r1, y1, sinf(a1) * r1);
      mb_quad(p0, p1, q1, q0, (i == 1) ? 0xE070A8FF : ((k & 1) ? MANTLE : SPOT), cin);
    }
  }
  bipyramid(V(0, -40, 0), 0.6f, 0, 3.0f, 4, 0.785f, MANTLE_D, MANTLE_D);
  M_TENTACLE = mb_end(S / 2);
}

void models_build(void) {
  build_ship();
  build_saucer(&M_SAUCER, 0x8C9CA8FF, 0x2E6E46FF, 0x5CF0A0FF);
  build_saucer(&M_ELITE, 0xC04040FF, 0x601818FF, 0xFFB040FF);
  build_small();
  build_kraken();
}
