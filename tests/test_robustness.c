/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * Tests for the edges of the input: shadows without a stencil, texture coordinates far from the origin, shared
 * edges that are clipped, emitters whose particles never live, damaged IQM files, .map brushes that do not close,
 * OBJ files whose faces are all broken.
 *
 *   test_robustness <output folder>   (the folder is not used: nothing is written)
 */
#include "r3dsr.h"
#include "r3dsr_model.h"
#include "r3dsr_particles.h"
#include "test_util.h"

#define W 256
#define H 192

static uint16_t color[W * H], depth[W * H];
static uint8_t stencil[W * H];
static r3_clip_vertex scratch[64];
static const uint16_t quad_indices[6] = { 0, 1, 2, 0, 2, 3 };

static void setup(r3_context *ctx, uint8_t *stencil_buffer)
{
    r3_init(ctx, W, H, color, depth, stencil_buffer, scratch, 64);
    r3_mat4 view = r3_mat4_identity();
    r3_set_camera(ctx, &view, 1.2f, 0.1f);
    ctx->ambient = r3_vec3_make(1.0f, 1.0f, 1.0f);
    r3_clear(ctx, 0x0000);
}

static r3_vertex vertex(float x, float y, float z, float u, float v)
{
    r3_vertex r;
    memset(&r, 0, sizeof r);
    r.position = r3_vec3_make(x, y, z);
    r.normal = r3_vec3_make(0.0f, 0.0f, 1.0f);
    r.u = u;
    r.v = v;
    return r;
}

static void test_shadows_without_stencil(void)
{
    r3_context ctx;
    setup(&ctx, NULL);
    for (int i = 0; i < W * H; i++) color[i] = 0x1234;
    r3_apply_shadows(&ctx); /* crashed: it read the stencil through NULL */
    int same = 1;
    for (int i = 0; i < W * H; i++) same &= color[i] == 0x1234;
    CHECK(same, "r3_apply_shadows without a stencil should leave the picture alone");
}

/* A quad facing the camera with u from offset to offset + 1 over a 64-texel gradient: the green rises left to
   right, wherever on the repeating texture the quad lies. Returns how many times it fell along the middle row;
   rise is how far it rose from the first pixel to the last (63 for the whole gradient). */
static int gradient_breaks(float offset, int *drawn, int *rise)
{
    static uint16_t texels[64 * 64];
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) texels[y * 64 + x] = (uint16_t)(x << 5);
    r3_texture texture;
    memset(&texture, 0, sizeof texture);
    texture.texels = texels;
    texture.width_bits = texture.height_bits = 6;
    r3_context ctx;
    setup(&ctx, NULL);
    r3_vertex v[4] = { vertex(-1, -1, -2, offset, 0), vertex(1, -1, -2, offset + 1, 0), vertex(1, 1, -2, offset + 1, 1),
                       vertex(-1, 1, -2, offset, 1) };
    r3_mesh mesh;
    memset(&mesh, 0, sizeof mesh);
    mesh.vertices = v;
    mesh.indices = quad_indices;
    mesh.vertex_count = 4;
    mesh.triangle_count = 2;
    mesh.texture = &texture;
    r3_mat4 identity = r3_mat4_identity();
    r3_draw_mesh(&ctx, &mesh, &identity);
    int y = H / 2, previous = -1, breaks = 0, first = -1;
    *drawn = 0;
    for (int x = 0; x < W; x++) {
        if (!depth[y * W + x]) continue;
        int g = (color[y * W + x] >> 5) & 63;
        if (previous >= 0 && g < previous) breaks++;
        if (first < 0) first = g;
        previous = g;
        (*drawn)++;
    }
    *rise = previous - first;
    return breaks;
}

static void test_far_texture_coordinates(void)
{
    static const float offsets[] = { 0.0f, 100.0f, 511.0f, 600.0f, 5000.0f, -3000.0f };
    for (int i = 0; i < 6; i++) {
        int drawn, rise, breaks = gradient_breaks(offsets[i], &drawn, &rise);
        CHECK(drawn > 100 && breaks == 0 && rise > 50,
              "a 64-texel gradient at u = %g: %d pixels, %d falls, rises by %d (the texture should repeat)",
              (double)(offsets[i] * 64.0f), drawn, breaks, rise);
    }
}

static uint32_t rng = 1u;
static float random_float(void)
{
    rng = rng * 1664525u + 1013904223u;
    return (float)(rng >> 8) / 16777216.0f;
}

/* Random planar quads, many of them cut by the near or the side planes, drawn as two additive triangles: no pixel
   of the shared diagonal may be drawn twice or left out, clipped or not. */
static void test_clipped_shared_edges(void)
{
    static uint16_t dim = 8 << 11;
    r3_texture texture;
    memset(&texture, 0, sizeof texture);
    texture.texels = &dim;
    static const uint16_t first[3] = { 0, 1, 2 }, second[3] = { 0, 2, 3 }, first_back[3] = { 0, 2, 1 }, second_back[3] = { 0, 3, 2 };
    long doubled = 0, gaps = 0;
    for (int n = 0; n < 4000; n++) {
        r3_context ctx;
        setup(&ctx, NULL);
        r3_vertex v[4];
        float cx = (random_float() - 0.5f) * 4.0f, cy = (random_float() - 0.5f) * 4.0f, cz = -random_float() * 4.0f - 0.5f;
        r3_vec3 e1 = r3_vec3_make(random_float() - 0.5f, random_float() - 0.5f, random_float() - 0.5f);
        r3_vec3 e2 = r3_vec3_make(random_float() - 0.5f, random_float() - 0.5f, random_float() - 0.5f);
        float size = 2.0f + 10.0f * random_float(), start = 6.2831853f * random_float();
        for (int i = 0; i < 4; i++) {
            float a = start + (float)i * 1.5707963f + 0.5f * (random_float() - 0.5f);
            float c = cosf(a) * size, s = sinf(a) * size;
            v[i] = vertex(cx + e1.x * c + e2.x * s, cy + e1.y * c + e2.y * s, cz + e1.z * c + e2.z * s, 0, 0);
        }
        r3_mesh mesh;
        memset(&mesh, 0, sizeof mesh);
        mesh.vertices = v;
        mesh.vertex_count = 4;
        mesh.triangle_count = 1;
        mesh.texture = &texture;
        mesh.blend = R3_BLEND_ADD;
        r3_mat4 identity = r3_mat4_identity();
        /* each triangle both ways round, so whichever faces the camera draws */
        mesh.indices = first; r3_draw_mesh(&ctx, &mesh, &identity);
        mesh.indices = first_back; r3_draw_mesh(&ctx, &mesh, &identity);
        mesh.indices = second; r3_draw_mesh(&ctx, &mesh, &identity);
        mesh.indices = second_back; r3_draw_mesh(&ctx, &mesh, &identity);
        for (int y = 0; y < H; y++)
            for (int x = 1; x + 1 < W; x++) {
                int r = color[y * W + x] >> 11;
                if (r >= 14) doubled++;
                /* a quad is convex, so what it covers of a row is one run: a hole inside the run is a crack */
                if (r == 0 && (color[y * W + x - 1] >> 11) && (color[y * W + x + 1] >> 11)) gaps++;
            }
    }
    CHECK(doubled == 0 && gaps == 0, "4000 clipped quads: %ld pixels drawn twice, %ld left out on the shared edge", doubled, gaps);
}

static void test_emitter_that_never_spawns(void)
{
    static r3_particle particles[64];
    static r3_sprite sprites[64];
    r3_emitter_desc d;
    memset(&d, 0, sizeof d);
    d.direction = r3_vec3_make(0, 1, 0);
    d.life_min = d.life_max = 0.0f; /* every particle dies at birth */
    d.rate = 1e9f;
    d.size_start = d.size_end = 0.1f;
    r3_emitter e;
    r3_emitter_init(&e, &d, particles, sprites, 64, 1);
    r3_emitter_update(&e, 1.0f / 30.0f); /* looped forever: the debt grew past what a float can count down */
    r3_emitter_update(&e, 10.0f);
    d.rate = INFINITY;
    r3_emitter_init(&e, &d, particles, sprites, 64, 1);
    r3_emitter_update(&e, 1.0f / 30.0f);
    CHECK(e.count == 0, "an emitter whose particles never live should return with none (%d)", e.count);
    /* and with particles that do live, a huge rate fills the pool */
    d.life_min = d.life_max = 1.0f;
    d.rate = 1e9f;
    r3_emitter_init(&e, &d, particles, sprites, 64, 1);
    r3_emitter_update(&e, 1.0f / 30.0f);
    CHECK(e.count == 64, "a huge rate fills the pool (%d)", e.count);
}

/* ---- IQM ---- */

static unsigned char iqm[4096];
static void put32(size_t at, uint32_t v)
{
    iqm[at] = (unsigned char)v; iqm[at + 1] = (unsigned char)(v >> 8);
    iqm[at + 2] = (unsigned char)(v >> 16); iqm[at + 3] = (unsigned char)(v >> 24);
}
static void put_float(size_t at, float f) { uint32_t v; memcpy(&v, &f, 4); put32(at, v); }

/* One triangle on one joint, with one looping animation of up to 2 frames, and no frame channels: every frame is
   the rest pose. The joint's blend index is a float (blend_index). Returns the size. */
static size_t build_iqm(uint32_t frame_count, float framerate, float blend_index)
{
    memset(iqm, 0, sizeof iqm);
    memcpy(iqm, "INTERQUAKEMODEL", 16);
    put32(16, 2);
    size_t at = 124;
    size_t text = at; memcpy(iqm + at, "\0m\0j\0a\0\0", 8); at += 8;
    size_t meshes = at; at += 24;
    size_t arrays = at; at += 40;
    size_t positions = at; at += 36;
    size_t indices = at; at += 12;
    size_t triangles = at; at += 12;
    size_t joints = at; at += 48;
    size_t poses = at; at += 88;
    size_t anims = at; at += 20;
    put32(28, 8); put32(32, (uint32_t)text);
    put32(36, 1); put32(40, (uint32_t)meshes);
    put32(44, 2); put32(48, 3); put32(52, (uint32_t)arrays);
    put32(56, 1); put32(60, (uint32_t)triangles);
    put32(68, 1); put32(72, (uint32_t)joints);
    put32(76, 1); put32(80, (uint32_t)poses);
    put32(84, 1); put32(88, (uint32_t)anims);
    put32(92, frame_count); put32(96, 0); put32(100, (uint32_t)at);
    put32(meshes + 4, 1); put32(meshes + 8, 0); put32(meshes + 12, 3); put32(meshes + 16, 0); put32(meshes + 20, 1);
    /* positions: float x 3; blend indices: float x 1 */
    put32(arrays, 0); put32(arrays + 8, 7); put32(arrays + 12, 3); put32(arrays + 16, (uint32_t)positions);
    put32(arrays + 20, 4); put32(arrays + 28, 7); put32(arrays + 32, 1); put32(arrays + 36, (uint32_t)indices);
    static const float p[9] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
    for (int i = 0; i < 9; i++) put_float(positions + (size_t)i * 4, p[i]);
    for (int i = 0; i < 3; i++) put_float(indices + (size_t)i * 4, blend_index);
    put32(triangles, 0); put32(triangles + 4, 1); put32(triangles + 8, 2);
    put32(joints, 3); put32(joints + 4, 0xFFFFFFFFu); put_float(joints + 8 + 6 * 4, 1.0f);
    for (int k = 7; k < 10; k++) put_float(joints + 8 + (size_t)k * 4, 1.0f);
    put32(poses, 0xFFFFFFFFu); put32(poses + 4, 0);
    put_float(poses + 8 + 6 * 4, 1.0f);
    for (int k = 7; k < 10; k++) put_float(poses + 8 + (size_t)k * 4, 1.0f);
    put32(anims, 5); put32(anims + 4, 0); put32(anims + 8, frame_count < 2 ? frame_count : 2);
    put_float(anims + 12, framerate); put32(anims + 16, 1);
    put32(20, (uint32_t)at);
    return at;
}

static void test_damaged_iqm(void)
{
    r3_load_params params;
    memset(&params, 0, sizeof params);
    r3_skin skin;

    /* 0x05555555 frames and no channels: the block size wrapped to 25 bytes on 32-bit CPUs, then got 4 GB */
    size_t size = build_iqm(0x05555555u, 24.0f, 0.0f);
    int ok = r3_load_iqm(&skin, iqm, size, &params);
    CHECK(!ok && params.error[0], "an IQM claiming 89 million frames with no channels should be refused (%s)", params.error);
    if (ok) r3_skin_free(&skin);

    /* a framerate of 3e38: the frame became infinite, fmodf made it NaN, and the sample read far outside the frames */
    size = build_iqm(2, 3.0e38f, 0.0f);
    ok = r3_load_iqm(&skin, iqm, size, &params);
    CHECK(ok, "an IQM with a huge framerate should still load (%s)", params.error);
    if (ok) {
        r3_skin_instance instance;
        if (r3_skin_instance_init(&instance, &skin)) {
            r3_skin_sample(&instance, 0, 2.0f);
            r3_skin_sample(&instance, 0, INFINITY);
            r3_skin_sample(&instance, 0, -INFINITY);
            int finite = 1;
            for (int k = 0; k < 16; k++) finite &= fabsf(instance.joints[0].m[k]) <= 1e30f;
            CHECK(finite, "sampling at an infinite frame should give the first frame");
            r3_skin_instance_free(&instance);
        }
        r3_skin_free(&skin);
    }

    /* a blend index of 3e38 as a float: converting it to an int is undefined; it must count as joint 0 */
    size = build_iqm(2, 24.0f, 3.0e38f);
    ok = r3_load_iqm(&skin, iqm, size, &params);
    CHECK(ok, "an IQM with an absurd blend index should still load (%s)", params.error);
    if (ok) r3_skin_free(&skin);
}

/* ---- .map and OBJ ---- */

static int load_map(const char *text, r3_map *map)
{
    r3_load_params params;
    memset(&params, 0, sizeof params);
    return r3_load_map(map, text, strlen(text), &params);
}

static void test_open_brushes(void)
{
    static const char box[] =
        "{\n\"classname\" \"worldspawn\"\n{\n"
        "( -64 192 80 ) ( -64 -64 80 ) ( -64 -64 64 ) a -64 0 0 0.5 1\n"
        "( -64 -64 64 ) ( -64 -64 80 ) ( 64 -64 80 ) a 64 0 0 0.5 1\n"
        "( 64 192 64 ) ( -64 192 64 ) ( -64 -64 64 ) a 0 0 0 0.5 0.5\n"
        "( 64 -64 80 ) ( -64 -64 80 ) ( -64 192 80 ) a 0 0 0 0.5 0.5\n"
        "( 64 192 80 ) ( -64 192 80 ) ( -64 192 64 ) a 64 0 0 0.5 1\n"
        "( 64 192 64 ) ( 64 -64 64 ) ( 64 -64 80 ) a -64 0 0 0.5 1\n}\n";
    static const char one_face[] = "{\n( 0 0 0 ) ( 0 64 0 ) ( 64 0 0 ) floor 0 0 0 1 1\n}\n";
    static const char slab[] = "{\n( 64 192 64 ) ( -64 192 64 ) ( -64 -64 64 ) a 0 0 0 0.5 0.5\n"
                               "( 64 -64 80 ) ( -64 -64 80 ) ( -64 192 80 ) a 0 0 0 0.5 0.5\n}\n";
    char text[2048];
    r3_map alone, with_one_face, with_slab;
    snprintf(text, sizeof text, "%s}\n", box);
    int ok = load_map(text, &alone);
    CHECK(ok, "the box should load");
    snprintf(text, sizeof text, "%s%s}\n", box, one_face);
    int ok_face = load_map(text, &with_one_face);
    snprintf(text, sizeof text, "%s%s}\n", box, slab);
    int ok_slab = load_map(text, &with_slab);
    CHECK(ok && ok_face && ok_slab, "maps with open brushes should still load");
    if (ok && ok_face && ok_slab) {
        CHECK(with_one_face.model.triangle_count == alone.model.triangle_count &&
                  vec_close(with_one_face.model.bounds_max, alone.model.bounds_max, 1e-3f),
              "a brush of one face should be left out (%d triangles against %d, bounds up to %g)",
              with_one_face.model.triangle_count, alone.model.triangle_count, (double)with_one_face.model.bounds_max.x);
        CHECK(with_slab.model.triangle_count == alone.model.triangle_count &&
                  vec_close(with_slab.model.bounds_min, alone.model.bounds_min, 1e-3f),
              "a brush open at its sides should be left out (%d triangles against %d)", with_slab.model.triangle_count,
              alone.model.triangle_count);
    }
    if (ok) r3_map_free(&alone);
    if (ok_face) r3_map_free(&with_one_face);
    if (ok_slab) r3_map_free(&with_slab);
}

static void test_obj_broken_faces(void)
{
    static const char broken[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\nf 0 1 2\n";
    r3_load_params params;
    memset(&params, 0, sizeof params);
    r3_model model;
    int ok = r3_load_obj(&model, broken, sizeof broken - 1, NULL, 0, &params);
    CHECK(!ok && strstr(params.error, "no faces"), "an OBJ whose faces are all broken should fail with \"no faces\" (%d, %s)",
          ok, params.error);
    if (ok) r3_model_free(&model);

    /* two materials, one of them with only a broken face: no empty mesh for it */
    static const char mixed[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl a\nf 1 2 3\nusemtl b\nf 1 2 7\n";
    memset(&params, 0, sizeof params);
    ok = r3_load_obj(&model, mixed, sizeof mixed - 1, NULL, 0, &params);
    CHECK(ok && model.mesh_count == 1, "a material with only broken faces should make no mesh (%d meshes)", ok ? model.mesh_count : -1);
    if (ok) r3_model_free(&model);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_shadows_without_stencil();
    test_far_texture_coordinates();
    test_clipped_shared_edges();
    test_emitter_that_never_spawns();
    test_damaged_iqm();
    test_open_brushes();
    test_obj_broken_faces();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
