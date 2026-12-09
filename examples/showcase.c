/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * The README pictures: a level loaded from a Quake .map (examples/assets/showcase.map) with normal-mapped
 * walls and floor, an alpha-cut grate, glass, Blender's Suzanne from an OBJ, a crate casting a stencil shadow,
 * fire, smoke and sparks, and the UI on top.
 *
 *   showcase <repository root> <output folder>
 *
 * Writes hero.bmp, normal_maps.bmp, ui.bmp and ui_skin.bmp (the same menu in a skin of its own), and prints how
 * long a frame takes.
 */
#include "r3dsr.h"
#include "r3dsr_model.h"
#include "r3dsr_particles.h"
#include "ui3dsr_r3dsr.h"
#include "../support/r3dsr_bmp.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WIDTH 480
#define HEIGHT 270

static uint16_t color[WIDTH * HEIGHT], depth[WIDTH * HEIGHT];
static uint8_t stencil[WIDTH * HEIGHT];

static char *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *data = (char *)malloc((size_t)length + 1);
    if (data && fread(data, 1, (size_t)length, file) != (size_t)length) { free(data); data = NULL; }
    fclose(file);
    if (data) { data[length] = '\0'; *size = (size_t)length; }
    return data;
}

/* ---- procedural textures with height maps for the normal maps ---- */

static uint32_t noise_state = 1;
static int noise(void) { noise_state = noise_state * 1103515245u + 12345u; return (int)((noise_state >> 16) & 255); }

typedef struct {
    uint16_t texels[64 * 64];
    uint8_t height[64 * 64], alpha[64 * 64];
    int8_t xyz[64 * 64 * 3];
    r3_texture texture;
    r3_normal_map normals;
} surface;

static surface bricks, tiles, stone, grate, wood;

/* bilinear filtering on every surface's texture (the grate has alpha and stays nearest) */
static void set_bilinear(int on)
{
    surface *all[] = { &bricks, &tiles, &stone, &grate, &wood };
    for (int i = 0; i < (int)(sizeof all / sizeof all[0]); i++) all[i]->texture.bilinear = (uint8_t)on;
}

static void finish(surface *s, int bits, float strength, int with_alpha)
{
    s->texture.texels = s->texels;
    s->texture.width_bits = s->texture.height_bits = (uint8_t)bits;
    s->texture.alpha = with_alpha ? s->alpha : NULL;
    if (strength > 0.0f) r3_normal_map_from_height(&s->normals, s->xyz, s->height, bits, bits, strength);
}

static void make_surfaces(void)
{
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int i = y * 64 + x, grain = noise() & 31;
            /* bricks: 32 x 16 with half-brick offsets, bevelled */
            int row = y / 16, bx = (x + (row & 1) * 16) % 32, by = y % 16;
            int mortar = by < 2 || bx < 2, bevel = by < 4 || bx < 4 || by > 13 || bx > 29;
            bricks.height[i] = (uint8_t)(mortar ? 10 : bevel ? 150 + grain / 2 : 200 + grain / 2);
            bricks.texels[i] = mortar ? r3_rgb565(170, 165, 150) : r3_rgb565(150 + grain, 70 + grain / 2, 52 + (row * 7 % 20));
            /* floor tiles: 32 x 32, grout lines */
            int tx = x % 32, ty = y % 32, grout = tx < 2 || ty < 2;
            int shade = ((x / 32 + y / 32) & 1) ? 20 : 0;
            tiles.height[i] = (uint8_t)(grout ? 0 : 180 + grain / 4);
            tiles.texels[i] = grout ? r3_rgb565(60, 58, 55) : r3_rgb565(150 + shade + grain / 2, 145 + shade + grain / 2, 135 + shade + grain / 2);
            /* stone blocks: 64 x 21-ish courses */
            int course = y / 21, sx = (x + course * 24) % 64, sy = y % 21;
            int joint = sy < 2 || sx < 2;
            stone.height[i] = (uint8_t)(joint ? 20 : 170 + (noise() & 63));
            stone.texels[i] = joint ? r3_rgb565(70, 70, 72) : r3_rgb565(120 + grain, 118 + grain, 112 + grain);
            /* crate planks */
            int plank = (y / 16) & 1, edge = x < 3 || x > 60 || y < 3 || y > 60, seam = y % 16 == 0;
            wood.height[i] = (uint8_t)(edge ? 255 : seam ? 40 : 150 + (noise() & 31));
            wood.texels[i] = edge ? r3_rgb565(90, 62, 36) : r3_rgb565(150 + grain + plank * 15, 104 + grain / 2, 58);
            /* grate: bars every 8 texels, the rest see-through */
            int bar = (x % 16) < 3 || (y % 16) < 3;
            grate.texels[i] = r3_rgb565(95 + grain, 100 + grain, 110 + grain);
            grate.alpha[i] = bar ? 255 : 0;
            grate.height[i] = bar ? 255 : 0;
        }
    finish(&bricks, 6, 3.0f, 0);
    finish(&tiles, 6, 2.0f, 0);
    finish(&stone, 6, 2.0f, 0);
    finish(&wood, 6, 2.5f, 0);
    finish(&grate, 6, 3.0f, 1);
}

static uint16_t glass_texels[4] = { 0x7DDF, 0x7DDF, 0x7DDF, 0x7DDF }, copper_texels[4] = { 0xD48A, 0xD48A, 0xD48A, 0xD48A };
static r3_texture glass = { glass_texels, 1, 1, NULL, 0 }, copper = { copper_texels, 1, 1, NULL, 0 };

static const r3_texture *resolve(void *user, r3_material *m)
{
    (void)user;
    const char *n = m->name;
    if (strcmp(n, "wall/brick") == 0) { m->normal_map = &bricks.normals; return &bricks.texture; }
    if (strcmp(n, "floor/tiles") == 0) { m->normal_map = &tiles.normals; return &tiles.texture; }
    if (strcmp(n, "pillar/stone") == 0) { m->normal_map = &stone.normals; return &stone.texture; }
    if (strcmp(n, "{grate") == 0) { m->normal_map = &grate.normals; return &grate.texture; } /* alpha cut by its name */
    if (strcmp(n, "glass/pane") == 0) { m->blend = R3_BLEND_ALPHA; m->transparency = 130; return &glass; }
    return &copper;
}

/* ---- the crate: a closed cube with adjacency, so it can cast a stencil shadow ---- */

static r3_vertex crate_vertices[24];
static uint16_t crate_indices[36];
static int32_t crate_adjacency[36];
static r3_mesh_edge crate_edges[36];
static float crate_tangents[24 * 4];
static r3_mesh crate;

static void make_crate(void)
{
    static const float normals[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    static const float tangents[6][3] = { { 0, 0, -1 }, { 0, 0, 1 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 } };
    static const float corners[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int f = 0; f < 6; f++) {
        r3_vec3 n = r3_vec3_make(normals[f][0], normals[f][1], normals[f][2]);
        r3_vec3 t = r3_vec3_make(tangents[f][0], tangents[f][1], tangents[f][2]);
        r3_vec3 b = r3_vec3_make(n.y * t.z - n.z * t.y, n.z * t.x - n.x * t.z, n.x * t.y - n.y * t.x);
        for (int c = 0; c < 4; c++) {
            r3_vertex *v = &crate_vertices[f * 4 + c];
            memset(v, 0, sizeof *v);
            float cu = corners[c][0], cv = corners[c][1];
            v->position = r3_vec3_make((n.x + t.x * cu + b.x * cv) * 0.5f, (n.y + t.y * cu + b.y * cv) * 0.5f, (n.z + t.z * cu + b.z * cv) * 0.5f);
            v->normal = n;
            v->u = (cu + 1.0f) * 0.5f;
            v->v = (1.0f - cv) * 0.5f;
        }
        uint16_t base = (uint16_t)(f * 4);
        uint16_t *o = &crate_indices[f * 6];
        o[0] = base; o[1] = (uint16_t)(base + 1); o[2] = (uint16_t)(base + 2);
        o[3] = base; o[4] = (uint16_t)(base + 2); o[5] = (uint16_t)(base + 3);
    }
    memset(&crate, 0, sizeof crate);
    crate.vertices = crate_vertices;
    crate.indices = crate_indices;
    crate.vertex_count = 24;
    crate.triangle_count = 12;
    crate.texture = &wood.texture;
    r3_mesh_build_adjacency(&crate, crate_adjacency);
    crate.edge_count = r3_mesh_build_edges(&crate, crate_edges);
    crate.edges = crate_edges;
    r3_mesh_build_tangents(&crate, crate_tangents);
    crate.normal_map = &wood.normals;
    crate.tangents = crate_tangents;
}

/* ---- the scene ---- */

typedef struct {
    r3_map map;
    r3_model suzanne;
    r3_mat4 suzanne_matrix, crate_matrix;
    r3_vec3 eye, target;
    r3_light lights[4];
    int light_count;
    r3_emitter fire, smoke, sparks;
    r3_clip_vertex *scratch;
    int scratch_capacity;
    r3_vertex_light *baked; /* the static meshes' light under the scene's own lights: see bake_lighting */
    r3_vertex_light crate_light[24];
    int32_t *adjacency;   /* the level's and the model's, for their edges */
    r3_mesh_edge *edges;  /* the edges that show, smoothed every frame: see find_edges */
} scene;

static r3_particle fire_p[500], smoke_p[300], spark_p[300];
static r3_sprite fire_s[500], smoke_s[300], spark_s[300];
static uint16_t disc_texels[32 * 32];
static uint8_t disc_alpha[32 * 32];
static r3_texture disc;

static float value_float(const r3_map_entity *e, const char *key, float fallback)
{
    const char *v = r3_map_value(e, key);
    return v ? (float)atof(v) : fallback;
}

static void bake_lighting(scene *s);
static void find_edges(scene *s);

static int load_scene(scene *s, const char *root)
{
    char path[512];
    size_t size;
    memset(s, 0, sizeof *s);
    snprintf(path, sizeof path, "%s/examples/assets/showcase.map", root);
    char *text = read_file(path, &size);
    if (!text) { printf("cannot read %s\n", path); return 0; }
    r3_load_params p;
    memset(&p, 0, sizeof p);
    p.resolve_texture = resolve;
    p.subdivide = 32.0f; /* cells of one engine unit: room for the per-vertex lights */
    int ok = r3_load_map(&s->map, text, size, &p);
    free(text);
    if (!ok) { printf("map: %s\n", p.error); return 0; }

    r3_vec3 fire_at = r3_vec3_make(0, 0, 0);
    for (int i = 0; i < s->map.entity_count; i++) {
        const r3_map_entity *e = &s->map.entities[i];
        r3_vec3 at;
        if (!r3_map_point(&s->map, e, "origin", &at)) continue;
        if (strcmp(e->classname, "info_player_start") == 0) {
            s->eye = r3_vec3_make(at.x, at.y + 0.5f, at.z); /* eye height; it looks at the model below */
        } else if (strcmp(e->classname, "light") == 0 && s->light_count < 4) {
            r3_light *l = &s->lights[s->light_count++];
            float rgb[3] = { 1, 1, 1 };
            const char *c = r3_map_value(e, "_color");
            for (int k = 0; c && k < 3; k++) { /* "r g b" */
                char *end;
                double value = strtod(c, &end);
                if (end == c) break;
                rgb[k] = (float)value;
                c = end;
            }
            l->type = R3_LIGHT_POINT;
            l->position = at;
            l->color = r3_vec3_make(rgb[0] * 1.4f, rgb[1] * 1.4f, rgb[2] * 1.4f);
            l->range = value_float(e, "range", 300.0f) * s->map.scale;
        } else if (strcmp(e->classname, "misc_fire") == 0) {
            fire_at = at;
        } else if (strcmp(e->classname, "misc_model") == 0) {
            float k = value_float(e, "scale", 1.0f);
            r3_mat4 t = r3_mat4_translation(at.x, at.y + 1.05f * k, at.z), sc = r3_mat4_scale(k, k, k);
            s->suzanne_matrix = r3_mat4_multiply(&t, &sc);
            s->target = r3_vec3_make(at.x - 1.2f, at.y + 1.0f * k, at.z);
            snprintf(path, sizeof path, "%s/tests/assets/%s", root, r3_map_value(e, "model"));
            char *obj = read_file(path, &size);
            if (!obj) { printf("cannot read %s\n", path); return 0; }
            memset(&p, 0, sizeof p);
            p.resolve_texture = resolve;
            ok = r3_load_obj(&s->suzanne, obj, size, NULL, 0, &p);
            free(obj);
            if (!ok) { printf("obj: %s\n", p.error); return 0; }
        } else if (strcmp(e->classname, "misc_crate") == 0) {
            float side = value_float(e, "size", 32.0f) * s->map.scale;
            r3_mat4 t = r3_mat4_translation(at.x, at.y + side * 0.5f, at.z), sc = r3_mat4_scale(side, side, side);
            r3_mat4 turn = r3_mat4_rotation_y(0.5f), local = r3_mat4_multiply(&turn, &sc);
            s->crate_matrix = r3_mat4_multiply(&t, &local);
        }
    }

    int need = s->map.model.max_vertex_count;
    if (s->suzanne.max_vertex_count > need) need = s->suzanne.max_vertex_count;
    s->scratch_capacity = need * 2;
    s->scratch = (r3_clip_vertex *)malloc((size_t)s->scratch_capacity * sizeof *s->scratch);

    r3_particle_disc(&disc, disc_texels, disc_alpha, 5, 0.0f);
    r3_emitter_desc d;
    memset(&d, 0, sizeof d);
    d.rate = 220.0f;
    d.position = r3_vec3_make(fire_at.x, fire_at.y + 0.1f, fire_at.z);
    d.position_spread = r3_vec3_make(0.25f, 0.0f, 0.25f);
    d.direction = r3_vec3_make(0, 1, 0);
    d.spread = 0.3f; d.speed_min = 1.0f; d.speed_max = 2.0f;
    d.life_min = 0.5f; d.life_max = 1.0f;
    d.gravity = r3_vec3_make(0, 0.8f, 0); d.drag = 0.8f;
    d.size_start = 0.7f; d.size_end = 0.1f;
    d.color_start = r3_vec3_make(1.0f, 0.85f, 0.35f); d.color_end = r3_vec3_make(1.0f, 0.18f, 0.0f);
    d.alpha_start = 1.0f; d.alpha_end = 0.0f;
    d.texture = &disc; d.blend = R3_BLEND_ADD;
    r3_emitter_init(&s->fire, &d, fire_p, fire_s, 500, 21);

    d.rate = 45.0f;
    d.position = r3_vec3_make(fire_at.x, fire_at.y + 1.6f, fire_at.z);
    d.position_spread = r3_vec3_make(0.15f, 0.05f, 0.15f);
    d.spread = 0.35f; d.speed_min = 0.5f; d.speed_max = 0.9f;
    d.life_min = 2.5f; d.life_max = 3.5f;
    d.gravity = r3_vec3_make(0.25f, 0.15f, 0); d.drag = 0.3f;
    d.size_start = 0.5f; d.size_end = 2.0f;
    d.color_start = r3_vec3_make(0.22f, 0.2f, 0.19f); d.color_end = r3_vec3_make(0.38f, 0.38f, 0.4f);
    d.alpha_start = 0.4f; d.alpha_end = 0.0f;
    d.blend = R3_BLEND_ALPHA;
    r3_emitter_init(&s->smoke, &d, smoke_p, smoke_s, 300, 22);

    memset(&d, 0, sizeof d);
    d.position = r3_vec3_make(fire_at.x, fire_at.y + 0.3f, fire_at.z);
    d.position_spread = r3_vec3_make(0.2f, 0.1f, 0.2f);
    d.direction = r3_vec3_make(0.2f, 1, 0.3f);
    d.spread = 0.7f; d.speed_min = 2.5f; d.speed_max = 5.0f;
    d.life_min = 0.6f; d.life_max = 1.4f;
    d.gravity = r3_vec3_make(0, -6.0f, 0);
    d.size_start = 0.09f; d.size_end = 0.04f;
    d.color_start = r3_vec3_make(1.0f, 0.95f, 0.6f); d.color_end = r3_vec3_make(1.0f, 0.45f, 0.1f);
    d.alpha_start = 1.0f; d.alpha_end = 0.4f;
    d.blend = R3_BLEND_ADD;
    r3_emitter_init(&s->sparks, &d, spark_p, spark_s, 300, 23);
    bake_lighting(s);
    find_edges(s);
    return 1;
}

/* The edges of the level and the model that can show - creases, borders, silhouettes - for the anti-aliasing
   pass. Most of the level's triangles are cells of flat faces, whose shared edges are left out. */
static void find_edges(scene *s)
{
    r3_model *models[2] = { &s->map.model, &s->suzanne };
    int triangles = 0;
    for (int m = 0; m < 2; m++)
        for (int i = 0; i < models[m]->mesh_count; i++) triangles += models[m]->meshes[i].triangle_count;
    s->adjacency = (int32_t *)malloc((size_t)triangles * 3 * sizeof *s->adjacency);
    s->edges = (r3_mesh_edge *)malloc((size_t)triangles * 3 * sizeof *s->edges);
    int32_t *adjacency = s->adjacency;
    r3_mesh_edge *edges = s->edges;
    for (int m = 0; m < 2; m++)
        for (int i = 0; i < models[m]->mesh_count; i++) {
            r3_mesh *mesh = &models[m]->meshes[i];
            r3_mesh_build_adjacency(mesh, adjacency);
            mesh->edge_count = r3_mesh_build_edges(mesh, edges);
            mesh->edges = edges;
            adjacency += mesh->triangle_count * 3;
            edges += mesh->edge_count;
        }
}

static void simulate(scene *s, float seconds)
{
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
        if (fmodf(t, 0.7f) < 1.0f / 60.0f) r3_emitter_burst(&s->sparks, 40);
        r3_emitter_update(&s->fire, 1.0f / 60.0f);
        r3_emitter_update(&s->smoke, 1.0f / 60.0f);
        r3_emitter_update(&s->sparks, 1.0f / 60.0f);
    }
}

/* the scene's lights: a dim moonlight from above, the map's lights, and an extra one if given */
static void set_lights(const scene *s, r3_context *ctx, const r3_light *extra)
{
    ctx->ambient = r3_vec3_make(0.13f, 0.13f, 0.17f);
    ctx->lights[0].type = R3_LIGHT_DIRECTIONAL;
    ctx->lights[0].direction = r3_vec3_normalize(r3_vec3_make(0.4f, -1.0f, -0.5f));
    ctx->lights[0].color = r3_vec3_make(0.22f, 0.24f, 0.32f);
    ctx->light_count = 1;
    for (int i = 0; i < s->light_count; i++) ctx->lights[ctx->light_count++] = s->lights[i];
    if (extra) ctx->lights[ctx->light_count++] = *extra;
}

/* Nothing in the scene moves but the particles, and the lights stay put: the level, the model and the crate are
   lit once here, and every frame after reads that instead of lighting the vertices again. */
static void bake_lighting(scene *s)
{
    r3_context ctx;
    r3_init(&ctx, WIDTH, HEIGHT, color, depth, stencil, s->scratch, s->scratch_capacity);
    set_lights(s, &ctx, NULL);
    r3_mat4 identity = r3_mat4_identity();
    int total = 0;
    for (int i = 0; i < s->map.model.mesh_count; i++) total += s->map.model.meshes[i].vertex_count;
    for (int i = 0; i < s->suzanne.mesh_count; i++) total += s->suzanne.meshes[i].vertex_count;
    s->baked = (r3_vertex_light *)malloc((size_t)total * sizeof *s->baked);
    r3_vertex_light *next = s->baked;
    for (int i = 0; i < s->map.model.mesh_count; i++) {
        r3_mesh *mesh = &s->map.model.meshes[i];
        r3_mesh_bake_lighting(&ctx, mesh, &identity, next);
        mesh->lighting = next;
        next += mesh->vertex_count;
    }
    for (int i = 0; i < s->suzanne.mesh_count; i++) {
        r3_mesh *mesh = &s->suzanne.meshes[i];
        r3_mesh_bake_lighting(&ctx, mesh, &s->suzanne_matrix, next);
        mesh->lighting = next;
        next += mesh->vertex_count;
    }
    r3_mesh_bake_lighting(&ctx, &crate, &s->crate_matrix, s->crate_light);
}

/* opaque scene, shadows, then everything see-through: the order the README describes */
static void render_from(scene *s, r3_context *ctx, int normal_maps, r3_vec3 eye, r3_vec3 target, const r3_light *extra)
{
    r3_init(ctx, WIDTH, HEIGHT, color, depth, stencil, s->scratch, s->scratch_capacity);
    r3_mat4 view = r3_mat4_look_at(eye, target, r3_vec3_make(0, 1, 0));
    r3_set_camera(ctx, &view, 1.05f, 0.05f);
    set_lights(s, ctx, extra);
    r3_clear(ctx, r3_rgb565(10, 12, 20));
    /* the baked light holds for the scene's own lights with normal maps on; any other look lights as it draws */
    const int baked = normal_maps && !extra;

    r3_mat4 identity = r3_mat4_identity();
    const r3_model *world = &s->map.model;
    for (int i = 0; i < world->mesh_count; i++) {
        r3_mesh mesh = world->meshes[i];
        if (mesh.blend != R3_BLEND_OPAQUE) continue;
        if (!normal_maps) mesh.normal_map = NULL;
        if (!baked) mesh.lighting = NULL;
        r3_draw_mesh(ctx, &mesh, &identity);
    }
    for (int i = 0; i < s->suzanne.mesh_count; i++) {
        r3_mesh mesh = s->suzanne.meshes[i];
        if (!baked) mesh.lighting = NULL;
        r3_draw_mesh(ctx, &mesh, &s->suzanne_matrix);
    }
    r3_mesh box = crate;
    if (!normal_maps) box.normal_map = NULL;
    if (baked) box.lighting = s->crate_light;
    r3_draw_mesh(ctx, &box, &s->crate_matrix);

    r3_draw_shadow_volume(ctx, &crate, &s->crate_matrix, &ctx->lights[1], 40.0f); /* the fire's light */
    r3_apply_shadows(ctx);

    /* anti-aliasing of the edges that show, before anything see-through: every blend reads the frame as it was */
    static uint16_t opaque_frame[WIDTH * HEIGHT];
    memcpy(opaque_frame, color, sizeof opaque_frame);
    for (int i = 0; i < world->mesh_count; i++)
        if (world->meshes[i].blend == R3_BLEND_OPAQUE) r3_smooth_mesh_edges(ctx, &world->meshes[i], &identity, opaque_frame);
    for (int i = 0; i < s->suzanne.mesh_count; i++)
        r3_smooth_mesh_edges(ctx, &s->suzanne.meshes[i], &s->suzanne_matrix, opaque_frame);
    r3_smooth_mesh_edges(ctx, &crate, &s->crate_matrix, opaque_frame);

    r3_emitter_draw(ctx, &s->fire);
    r3_emitter_draw(ctx, &s->sparks);
    /* the smoke is soft and stacks up many layers: half resolution, a quarter of the pixels */
    static uint16_t smoke_buffer[R3_LOWRES_SPRITE_BUFFER(WIDTH, HEIGHT)];
    r3_emitter_draw_lowres(ctx, &s->smoke, smoke_buffer);
    for (int i = 0; i < world->mesh_count; i++) {
        r3_mesh mesh = world->meshes[i];
        if (mesh.blend == R3_BLEND_OPAQUE) continue;
        if (!baked) mesh.lighting = NULL;
        r3_draw_mesh(ctx, &mesh, &identity);
    }
}

static void render(scene *s, r3_context *ctx, int normal_maps) { render_from(s, ctx, normal_maps, s->eye, s->target, NULL); }

/* ---- a skin for the pause menu: brass and stone, drawn here texel by texel ---- */

#define SKIN_BITS 6 /* a 64 x 64 atlas: eight 16 x 16 frames, then the icons */
static uint16_t skin_texels[1 << (2 * SKIN_BITS)];
static uint8_t skin_alpha[1 << (2 * SKIN_BITS)];
static ui3_texture skin_texture; /* the UI's own kind of texture: the same texels as an r3_texture's base level */
static ui3_skin skin;
static ui3_picture play_icon, quit_icon;

static int byte_of(int c) { return c < 0 ? 0 : c > 255 ? 255 : c; }

static void skin_put(int u, int v, int r, int g, int b, int a)
{
    int i = v << SKIN_BITS | u;
    skin_texels[i] = r3_rgb565((uint8_t)byte_of(r), (uint8_t)byte_of(g), (uint8_t)byte_of(b));
    skin_alpha[i] = (uint8_t)a;
}

/* a 16 x 16 frame at u0, v0: a dark outline with its corners cut, a bevel (light above and left, dark below and
   right), and a body that runs from `top` to `bottom`, grained a little like stone */
static ui3_frame skin_box(int u0, int v0, const int top[3], const int bottom[3], const int light[3], const int dark[3],
                            int body_alpha, int margin)
{
    for (int v = 0; v < 16; v++)
        for (int u = 0; u < 16; u++) {
            int edge = u == 0 || v == 0 || u == 15 || v == 15, corner = (u == 0 || u == 15) && (v == 0 || v == 15);
            int grain = ((u * 7 + v * 13) ^ (u * v)) % 5 - 2, c[3];
            for (int k = 0; k < 3; k++) c[k] = top[k] + (bottom[k] - top[k]) * v / 15 + grain;
            if (corner) skin_put(u0 + u, v0 + v, 0, 0, 0, 0);
            else if (edge) skin_put(u0 + u, v0 + v, 12, 10, 8, 255);
            else if (v == 1 || u == 1) skin_put(u0 + u, v0 + v, light[0], light[1], light[2], 255);
            else if (v == 14 || u == 14) skin_put(u0 + u, v0 + v, dark[0], dark[1], dark[2], 255);
            else skin_put(u0 + u, v0 + v, c[0], c[1], c[2], body_alpha);
        }
    ui3_frame f = { { &skin_texture, u0, v0, 16, 16 }, (uint8_t)margin, (uint8_t)margin, (uint8_t)margin, (uint8_t)margin };
    return f;
}

static void make_skin(void)
{
    static const int stone_top[3] = { 46, 42, 38 }, stone_bottom[3] = { 30, 27, 25 };
    static const int brass_light[3] = { 214, 172, 92 }, brass_dark[3] = { 104, 74, 36 };
    static const int brass_top[3] = { 196, 156, 76 }, brass_bottom[3] = { 132, 96, 44 };
    static const int slate_top[3] = { 74, 70, 64 }, slate_bottom[3] = { 52, 48, 44 }, slate_light[3] = { 108, 102, 92 };
    static const int warm_top[3] = { 104, 86, 58 }, warm_bottom[3] = { 76, 62, 42 };
    static const int ember_top[3] = { 236, 150, 48 }, ember_bottom[3] = { 178, 84, 24 }, ember_light[3] = { 255, 196, 110 };
    memset(skin_alpha, 0, sizeof skin_alpha);
    memset(&skin_texture, 0, sizeof skin_texture);
    skin_texture.texels = skin_texels;
    skin_texture.alpha = skin_alpha;
    skin_texture.width_bits = skin_texture.height_bits = SKIN_BITS;
    memset(&skin, 0, sizeof skin);
    skin.panel = skin_box(0, 0, stone_top, stone_bottom, brass_light, brass_dark, 255, 4);
    skin.title = skin_box(16, 0, brass_top, brass_bottom, brass_light, brass_dark, 255, 3);
    skin.widget = skin_box(32, 0, slate_top, slate_bottom, slate_light, stone_bottom, 255, 3);
    skin.widget_hot = skin_box(48, 0, warm_top, warm_bottom, brass_light, brass_dark, 255, 3);
    skin.widget_held = skin_box(0, 16, slate_bottom, slate_top, stone_bottom, slate_light, 255, 3);
    skin.selected = skin_box(16, 16, brass_top, brass_bottom, brass_light, brass_dark, 255, 3);
    skin.fill = skin_box(32, 16, ember_top, ember_bottom, ember_light, brass_dark, 170, 2);
    /* the focus: a gold ring two texels wide inside a dark rim, notched at the corners; its middle is not drawn */
    for (int v = 0; v < 16; v++)
        for (int u = 0; u < 16; u++) {
            int near_edge = u < v ? u : v, far_edge = 15 - u < 15 - v ? 15 - u : 15 - v;
            int ring = near_edge < far_edge ? near_edge : far_edge;
            int notch = (u < 4 || u > 11) && (v < 4 || v > 11) && ring == 3;
            if (ring == 0) skin_put(48 + u, 16 + v, 20, 14, 4, 255);
            else if (ring <= 2 || notch) skin_put(48 + u, 16 + v, 255, 214, ring == 2 ? 66 : 96, 255);
        }
    ui3_frame focus = { { &skin_texture, 48, 16, 16, 16 }, 4, 4, 4, 4 };
    skin.focus = focus;
    /* the tick, and two icons: play and a cross */
    static const char *const tick[7] = { "......#", ".....##", "#...##.", "##.##..", ".###...", "..#....", "......." };
    static const char *const play[8] = { "##......", "####....", "######..", "########",
                                         "########", "######..", "####....", "##......" };
    static const char *const cross[8] = { "##....##", "###..###", ".######.", "..####..",
                                          "..####..", ".######.", "###..###", "##....##" };
    for (int v = 0; v < 8; v++)
        for (int u = 0; u < 8; u++) {
            if (v < 7 && u < 7 && tick[v][u] == '#') skin_put(u, 32 + v, 255, 206, 90, 255);
            if (play[v][u] == '#') skin_put(8 + u, 32 + v, 150, 230, 120, 255);
            if (cross[v][u] == '#') skin_put(16 + u, 32 + v, 240, 110, 90, 255);
        }
    ui3_picture check = { &skin_texture, 0, 32, 7, 7 }, p = { &skin_texture, 8, 32, 8, 8 }, q = { &skin_texture, 16, 32, 8, 8 };
    skin.check = check;
    play_icon = p;
    quit_icon = q;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("usage: showcase <repository root> <output folder>\n");
        return 2;
    }
    const char *root = argv[1], *out = argv[2];
    char path[512];
    make_surfaces();
    make_crate();
    scene s;
    if (!load_scene(&s, root)) return 1;
    simulate(&s, 2.5f);

    r3_context ctx;
    clock_t start = clock();
    for (int i = 0; i < 20; i++) render(&s, &ctx, 1);
    double ms = 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC / 20.0;
    printf("hero frame: %dx%d, %d triangles in the level, %.2f ms\n", WIDTH, HEIGHT, s.map.model.triangle_count, ms);

    ui3 ui;
    ui3_init_r3dsr(&ui, &ctx, 1);
    ui3_input none;
    memset(&none, 0, sizeof none);
    none.pointer_x = none.pointer_y = -1;
    ui3_begin(&ui, &none);
    ui3_text(&ui, 6, 6, r3_rgb565(255, 225, 120), "R3DSR software renderer");
    ui3_text(&ui, 6, 17, r3_rgb565(170, 180, 200), "%dx%d RGB565, %.1f ms", WIDTH, HEIGHT, ms);
    ui3_end(&ui);
    snprintf(path, sizeof path, "%s/hero.bmp", out);
    save_bmp_565(path, color, WIDTH, HEIGHT);

    /* the same frame with bilinear filtering, timed the same way */
    set_bilinear(1);
    start = clock();
    for (int i = 0; i < 20; i++) render(&s, &ctx, 1);
    double bilinear_ms = 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC / 20.0;
    printf("hero frame with bilinear filtering: %.2f ms\n", bilinear_ms);
    snprintf(path, sizeof path, "%s/hero_bilinear.bmp", out);
    save_bmp_565(path, color, WIDTH, HEIGHT);
    set_bilinear(0);

    /* a close look at the back wall under a grazing lamp: the middle of the view without normal maps on the
       left, the same middle with them on the right */
    static uint16_t flat[WIDTH * HEIGHT];
    float wall = -384.0f * s.map.scale; /* the back wall's face, map y = 384 */
    r3_vec3 eye = r3_vec3_make(1.2f, 3.4f, wall + 4.2f), target = r3_vec3_make(1.2f, 3.0f, wall);
    r3_light lamp;
    memset(&lamp, 0, sizeof lamp);
    lamp.type = R3_LIGHT_POINT;
    lamp.position = r3_vec3_make(-0.6f, 4.8f, wall + 0.7f);
    lamp.color = r3_vec3_make(1.5f, 1.25f, 0.95f);
    lamp.range = 9.0f;
    render_from(&s, &ctx, 0, eye, target, &lamp);
    memcpy(flat, color, sizeof flat);
    render_from(&s, &ctx, 1, eye, target, &lamp);
    static uint16_t mapped[WIDTH * HEIGHT];
    memcpy(mapped, color, sizeof mapped);
    for (int y = 0; y < HEIGHT; y++) {
        memcpy(color + y * WIDTH, flat + y * WIDTH + WIDTH / 4, WIDTH / 2 * sizeof *color);
        memcpy(color + y * WIDTH + WIDTH / 2, mapped + y * WIDTH + WIDTH / 4, WIDTH / 2 * sizeof *color);
    }
    r3_fill_rect(&ctx, WIDTH / 2, 0, 1, HEIGHT, r3_rgb565(255, 255, 255), 255);
    ui3_begin(&ui, &none);
    ui3_text(&ui, 6, HEIGHT - 14, r3_rgb565(255, 255, 255), "vertex lighting");
    ui3_text(&ui, WIDTH / 2 + 6, HEIGHT - 14, r3_rgb565(255, 255, 255), "+ normal maps");
    ui3_end(&ui);
    snprintf(path, sizeof path, "%s/normal_maps.bmp", out);
    save_bmp_565(path, color, WIDTH, HEIGHT);

    /* a pause menu over the scene, focus moved with the pad */
    static int shadows = 1, particles = 1;
    static float volume = 0.7f, brightness = 0.55f;
    ui3_init_r3dsr(&ui, &ctx, 1);
    int pad[] = { -1, 1, 1, 1 };
    for (int f = 0; f < 4; f++) {
        render(&s, &ctx, 1);
        r3_fill_rect(&ctx, 0, 0, WIDTH, HEIGHT, 0, 110);
        ui3_input in = none;
        in.pressed = pad[f] == 1 ? UI3_NAV_DOWN : 0;
        ui3_begin(&ui, &in);
        ui3_panel_begin(&ui, "Paused", WIDTH / 2 - 90, 50, 180, 0);
        ui3_button(&ui, "Resume");
        ui3_checkbox(&ui, "Shadows", &shadows);
        ui3_checkbox(&ui, "Particles", &particles);
        ui3_slider(&ui, "Volume", &volume, 0.0f, 1.0f);
        ui3_slider(&ui, "Brightness", &brightness, 0.0f, 1.0f);
        ui3_separator(&ui);
        ui3_label(&ui, "Autosave");
        ui3_progress(&ui, 0.72f);
        ui3_button(&ui, "Quit to menu");
        ui3_panel_end(&ui);
        ui3_text(&ui, 6, HEIGHT - 14, r3_rgb565(170, 180, 200), "up/down: choose   left/right: change   A: press");
        ui3_end(&ui);
    }
    snprintf(path, sizeof path, "%s/ui.bmp", out);
    save_bmp_565(path, color, WIDTH, HEIGHT);

    /* the same menu in a skin of its own, with icons on two buttons */
    make_skin();
    ui3_init_r3dsr(&ui, &ctx, 1);
    ui.style.skin = &skin;
    ui.style.panel_alpha = 235;
    ui.style.text = r3_rgb565(236, 226, 204);
    ui.style.title_text = r3_rgb565(40, 26, 10);
    ui.style.border = r3_rgb565(132, 96, 44); /* the separator, in brass too */
    ui.style.padding = 3;
    for (int f = 0; f < 4; f++) {
        render(&s, &ctx, 1);
        r3_fill_rect(&ctx, 0, 0, WIDTH, HEIGHT, 0, 110);
        ui3_input in = none;
        in.pressed = pad[f] == 1 ? UI3_NAV_DOWN : 0;
        ui3_begin(&ui, &in);
        ui3_panel_begin(&ui, "Paused", WIDTH / 2 - 95, 30, 190, 0);
        ui3_button_icon(&ui, &play_icon, "Resume");
        ui3_checkbox(&ui, "Shadows", &shadows);
        ui3_checkbox(&ui, "Particles", &particles);
        ui3_slider(&ui, "Volume", &volume, 0.0f, 1.0f);
        ui3_slider(&ui, "Brightness", &brightness, 0.0f, 1.0f);
        ui3_separator(&ui);
        ui3_label(&ui, "Autosave");
        ui3_progress(&ui, 0.72f);
        ui3_button_icon(&ui, &quit_icon, "Quit to menu");
        ui3_panel_end(&ui);
        ui3_text(&ui, 6, HEIGHT - 14, r3_rgb565(170, 180, 200), "up/down: choose   left/right: change   A: press");
        ui3_end(&ui);
    }
    snprintf(path, sizeof path, "%s/ui_skin.bmp", out);
    save_bmp_565(path, color, WIDTH, HEIGHT);

    r3_map_free(&s.map);
    r3_model_free(&s.suzanne);
    free(s.adjacency);
    free(s.edges);
    free(s.scratch);
    printf("wrote hero.bmp, hero_bilinear.bmp, normal_maps.bmp, ui.bmp, ui_skin.bmp to %s\n", out);
    return 0;
}
