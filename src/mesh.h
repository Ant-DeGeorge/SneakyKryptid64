#pragma once
// Tiny procedural low-poly mesh builder for Tiny3D.
// Placeholder art for v0.1 — swap for Blender/glTF models later.
#include <libdragon.h>
#include <t3d/t3d.h>

typedef struct {
  T3DVertPacked *verts;
  int vcount;
  rspq_block_t *block;
} skmesh_t;

typedef struct { float x, y, z; } v3;

void mb_begin(void);
// Adds a flat-shaded triangle. The normal is made to point away from 'inside'.
void mb_tri(v3 a, v3 b, v3 c, uint32_t rgba, v3 inside);
void mb_quad(v3 a, v3 b, v3 c, v3 d, uint32_t rgba, v3 inside);
// Double-sided (two triangles back to back), for flat things like rings and fins.
void mb_tri2(v3 a, v3 b, v3 c, uint32_t rgba);
skmesh_t mb_end(float scale);

void mesh_draw(const skmesh_t *m);

// The game's models
void models_build(void);
extern skmesh_t M_SHIP, M_SAUCER, M_ELITE, M_SHOT, M_ORB, M_BIGORB, M_SHARD, M_RING,
              M_KRAKEN, M_TENTACLE;
