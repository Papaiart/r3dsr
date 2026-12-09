# R3DSR

**A small, portable software renderer in C99** by [PapaiArt](https://github.com/Papaiart).

![A level loaded from a Quake .map: normal-mapped brick walls and floor, an alpha-cut grate, glass, a lit
OBJ model, fire, smoke and sparks](docs/images/hero.png)

*A level loaded from a Quake `.map` file, drawn by R3DSR at 480 x 270 in RGB565 (shown at 2x): normal-mapped
walls and floor, an alpha-cut grate, a glass pane, Blender's Suzanne from an OBJ, a crate, fire, smoke and
sparks, with the edges anti-aliased. One frame takes about 3.5 ms on one core of a desktop CPU. Rendered by [examples/showcase.c](examples/showcase.c).*

R3DSR draws into a 16-bit colour buffer that you own and copy to the screen however your platform does it. It
allocates nothing, does no I/O and needs only the C standard library, so the same code runs on a PC, in a
browser, on a handheld, a microcontroller with an FPU or a homebrew console ([docs/platforms.md](docs/platforms.md)).

The [programmer's manual](docs/manual/r3dsr_manual.pdf) (PDF, 47 pages) explains every feature, with examples that
are compiled and run, and figures the engine drew itself.

## Features

- Perspective-correct textured triangles, a 16-bit depth buffer, near, far and frustum clipping, and meshes out of
  view skipped whole by their bounding spheres
- Mipmaps, chosen per span, also for normal maps and sprites; alpha-cut textures keep their coverage
- Optional bilinear filtering per texture, only where the texture is magnified
- Distance fog per pixel, for meshes and sprites in every blend mode
- Drawing one frame on several threads in bands of rows, with the same pixels as one thread
- Per-vertex lighting: ambient plus up to 8 directional or point lights, and lightmaps on top
- Normal maps that ride on the vertex lighting: plain Lambert per pixel for one light, for two multiplies and an add
- Stencil shadow volumes
- Alpha cut, translucent and additive blending, with dithered rounding so stacked layers keep their colour in 565
- Camera-facing sprites and allocation-free particle emitters (fire, smoke, sparks, dust)
- Lines and wireframes: depth-tested, fogged 3D lines, mesh edges that stay on their own surface even at grazing
  angles, and 2D lines; 2D images, stretched, tinted and blended
- Edge anti-aliasing for a few percent of the frame: silhouettes and creases blended by the exact coverage of each
  edge pixel, while textures stay sharp
- An immediate-mode UI: panels, buttons, checkboxes, sliders, choices, tabs, scrolling lists, confirmation windows
  and HUD text, in UTF-8 with two built-in fonts that have the accents; whole menus work with a gamepad alone (a
  focus that moves to the nearest widget, held directions that repeat, a stack of screens that CANCEL goes back
  through) or with the mouse; laid out in rows and grids, in a design resolution drawn sharp at a whole multiple
  of it, with HUD anchors inside a TV safe area; skinned with nine-slice frames from a texture, with pictures
  and icon buttons; key bindings; a HUD of bars that show what was just lost, counters, notices and button hints;
  a list of what happened each frame for the game's menu sounds; animations, off unless asked for
- Optional loaders: **Wavefront OBJ + MTL**, **Quake `.map`** (Quake, Quake 2/3, Valve 220) and **IQM** with
  skeletal animation; endian- and alignment-safe, and fuzzed

| Normal maps on the vertex lighting | The UI, driven with a gamepad |
|---|---|
| ![The same brick wall without and with normal maps](docs/images/normal_maps.png) | ![A pause menu with buttons, checkboxes, sliders and a progress bar over the scene](docs/images/ui.png) |

## Getting started

The sources can be dropped into any project: add the `.c` files you need and include the headers. CMake is there
for convenience:

```bash
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
build/Release/r3dsr_showcase . build    # renders the pictures above into build/
```

As a git submodule of your project:

```cmake
add_subdirectory(r3dsr)
target_link_libraries(my_game PRIVATE r3dsr::model) # renderer, UI, particles and loaders
# or r3dsr::r3dsr for everything but the loaders (no allocation anywhere)
```

| Files | What they are |
|---|---|
| `r3dsr.h`, `r3dsr.c` | The renderer |
| `r3dsr_particles.h`, `r3dsr_particles.c` | Particle emitters drawn as sprites |
| `r3dsr_ui.h`, `r3dsr_ui.c`, `r3dsr_font.h` | The UI and its two fonts (`tools/font_art.py` holds the glyph art, `tools/make_font.py` writes `r3dsr_font.h` and turns TrueType fonts into headers) |
| `r3dsr_model.h`, `r3dsr_model.c`, `r3dsr_obj.c`, `r3dsr_map.c`, `r3dsr_iqm.c` | Loaders and skinning (`r3dsr_model_internal.h` is private to them) |
| `demo.c` | A benchmark: a lightmapped floor, two cubes and their shadows; prints ms per frame |
| `examples/showcase.c` | The scene in the pictures |
| `tests/` | Fourteen test programs, run by `ctest`; `tests/assets` holds the exporter files they check against |

## Drawing

```c
static uint16_t color[320 * 240], depth[320 * 240];
static uint8_t stencil[320 * 240];
static r3_clip_vertex scratch[4096];               /* at least the largest mesh's vertex count */

r3_context ctx;
r3_init(&ctx, 320, 240, color, depth, stencil, scratch, 4096);
r3_set_camera(&ctx, &view, 1.0f, 0.1f);            /* view matrix, vertical field of view, near plane */
r3_clear(&ctx, r3_rgb565(20, 24, 34));
r3_draw_mesh(&ctx, &mesh, &model_matrix);
/* then copy `color` to the screen */
```

A frame is drawn in this order: opaque and alpha-cut meshes (and opaque lines), shadow volumes and
`r3_apply_shadows`, then everything see-through (translucent meshes from far to near, particles, translucent and
additive lines), then the UI.

## Transparency

A texture may carry an alpha byte per texel (`r3_texture.alpha`, 255 = solid); a mesh says how it is drawn:

| `r3_mesh` field | Effect |
|---|---|
| `alpha_cut` | Texels with less alpha are not drawn and write no depth: fences, foliage, grates. Stays opaque, so it needs no sorting. |
| `blend = R3_BLEND_ALPHA` | `colour * a + pixel * (1 - a)`: glass, water, smoke |
| `blend = R3_BLEND_ADD` | `pixel + colour * a`, saturating: fire, sparks, glows, lasers |
| `transparency` | Fades an ALPHA or ADD mesh as a whole: 0 = the texture's own alpha, 255 = invisible |

All of them are zero by default, so a mesh is opaque unless it says otherwise. ALPHA and ADD meshes are depth
tested but write no depth.

## Lightmaps

A mesh may carry a lightmap (`r3_mesh.lightmap`, RGB565) addressed by the vertices' second texture coordinates
(`lightmap_u`, `lightmap_v`): its light is added to the vertex lighting before the texture is multiplied by it.
Bake it in any tool and hand it over as an `r3_texture`.

## Mipmaps

A texture may carry smaller copies of itself after the base level, each half the size of the one before. Every
span of 16 pixels then reads the level whose texels come closest to one per pixel, so distant floors and walls
stop shimmering:

![A checkered floor running into the distance, without mipmaps on the left (moire) and with them on the right](docs/images/mipmaps.png)

*Rendered by [tests/test_mipmaps.c](tests/test_mipmaps.c) at 320 x 120, shown at 2x.*

```c
static uint16_t texels[R3_MIP_TEXELS(6, 6)];          /* the 64 x 64 base level first, room for the rest after it */
static uint8_t alpha[R3_MIP_TEXELS(6, 6)];            /* only for textures with alpha */
r3_texture grate;
r3_texture_build_mips(&grate, texels, alpha, 6, 6, 128);   /* 128: the alpha_cut it is drawn with, or 0 */

static int8_t xyz[R3_MIP_TEXELS(6, 6) * 3];
r3_normal_map_from_height(&bumps, xyz, height_pixels, 6, 6, 3.0f);
r3_normal_map_build_mips(&bumps, xyz);
```

The chain takes a third more memory than the base level (`R3_MIP_TEXELS`, or `r3_mip_chain_size` at run time).
Colours are averaged weighted by alpha, so see-through texels do not darken the edges around them. Given the cut,
an alpha-cut texture is rescaled level by level so the same share of it stays solid: plain averages would make
a grate's bars fade below the cut and vanish a few metres away. Sampling stays nearest-texel (unless the texture
asks for bilinear filtering, below), so the step from one level to the next shows as a line across the floor.

Textures without levels draw exactly as before, at the same speed. With levels, choosing them costs about 5 to 8
percent on small textures that fit in the cache anyway (64 x 64 on a desktop CPU), and the frame time stops
growing with the texture size: on the benchmark floor at 320 x 240 a 1024 x 1024 texture draws in 0.90 ms with
mipmaps and 0.94 ms without. On CPUs with small caches (handhelds, microcontrollers) the break-even comes sooner.

### Bilinear filtering

Up close a texture is magnified: one texel covers several pixels and shows as a block. With `bilinear` set, a
texture blends its four nearest texels in those spans instead, and so does its normal map, so the lighting of a
bumpy wall up close is smooth as well. Everywhere else it stays nearest:

![The same small texture up close, nearest on the left (blocks) and bilinear on the right (smooth)](docs/images/bilinear.png)

*Rendered by [tests/test_mipmaps.c](tests/test_mipmaps.c) at 320 x 120, shown at 2x.*

```c
bricks.bilinear = 1;   /* 0, the default, draws exactly as before */
```

The span decides from the same texels per pixel as the mip level: under one, it filters. Minified spans already
read a level close to one texel per pixel, where blending would only blur and cost. The blend is done on all
three 565 channels at once (spread apart in one 32-bit word, two multiplies a blend), in steps of 1/32.
The normal map shares the texture's four taps and weights when it is the same size. Its part of the lighting is
linear in the normal, so the four normals' terms are blended rather than their three components, and the
blended normal is not renormalized: between normals that differ it is a little shorter, which darkens the seam
slightly, as on GPUs that do not renormalize either. Textures with alpha and the lightmap stay nearest. Where a
surface stops being magnified, the switch to nearest can show as a line, like a mip level's.

The price depends on how much of the frame is close up: 4 reads and 3 blends per filtered pixel, and with a
normal map 4 more reads and the four terms. The showcase frame takes 3.80 to 3.90 ms instead of 3.55 to 3.65 ms
(about 7%). The Win32 demo's tour frame, with its normal-mapped walls close by, takes 17.4 ms instead of 14.2 ms
on one thread at 960 x 540 and 67 ms instead of 47 ms at 1920 x 1080; on 16 threads at 1920 x 1080, 11.5 ms
instead of 9.2 ms. Textures without the flag keep their own span loops and draw at the same speed as before.

## Fog

```c
uint16_t haze = r3_rgb565(150, 160, 180);
r3_set_fog(&ctx, haze, 3.0f, 30.0f);   /* starts 3 units in front of the camera, all fog from 30 on */
r3_clear(&ctx, haze);                  /* the background is the fog too */
```

![A checkered floor fading into a grey-blue haze towards the horizon](docs/images/fog.png)

*Rendered by [tests/test_fog.c](tests/test_fog.c) at 160 x 120, shown at 2x.*

Between the two distances (depth along the view direction) every mesh and sprite fades linearly into the fog
colour, worked out per pixel: exactly at the ends of each 16-pixel span and in a straight line between them, like
the texture coordinates. Opaque and translucent surfaces fade to the colour; additive ones (fire, sparks, glows)
fade out instead, so they do not light the fog up. The blend runs in 32 steps on all three channels at once, and
the ordered dither of the blending rounds the steps so they show no bands. The UI and `r3_fill_rect` are not
fogged. `end <= start` turns fog off, as `r3_init` leaves it; then meshes draw as before, at the same speed. On
the benchmark scene with fog over most of the floor a frame takes about 17 percent longer.

## Far plane and culling

```c
r3_set_far_plane(&ctx, 30.0f);         /* nothing further than 30 units is drawn; 0 = no far plane */
r3_mesh_build_bounds(&mesh);           /* once, for meshes you build yourself; the loaders do it */
```

Every triangle is clipped against the view: one wholly outside a plane is dropped, one across it is cut. The
near plane comes with `r3_set_camera`; the far plane is off unless `r3_set_far_plane` sets it, and then triangles
and lines are cut at it and sprites whose centre is past it are left out. With fog, the fog's end makes a good
far plane: past it everything is fog colour anyway, so with the background cleared to that colour and the frame
drawn in the order above (see-through things from far to near) the pixels stay the same and only the time goes
down. The one difference is shadows: surfaces past the plane are not drawn, so `r3_apply_shadows` no longer
darkens them in the fog. Shadow volumes themselves are not cut at the far plane, so their stencil counts stay
closed.

A mesh with bounds (`bounds_center`, `bounds_radius`) is tested as a whole first: when its sphere, placed by the
model matrix and the camera, is wholly outside the view - beside it, behind the near plane or past the far plane -
none of its vertices is transformed or lit. The sphere grows with whatever the matrix stretches, scale and shear
included, so a skipped mesh would not have drawn a pixel: the frame is byte for byte the one drawn without bounds.
`r3_mesh_build_bounds` fills them in, OBJ, MAP and IQM meshes get them when loaded, and `r3_skin_apply` updates
them for each pose. A mesh with `bounds_radius` 0, as one written before these fields existed, is never skipped.

## Several threads

R3DSR starts no threads itself, but a frame can be split between threads. The vertex work is shared out first:
`r3_prepare_mesh` transforms and lights a mesh's vertices once, into an array the caller gives it, and any thread
can prepare any mesh. Then every thread draws the whole frame into a band of rows, through a context of its own
over the same buffers (with its own scratch, which shadow volumes use), reading the prepared vertices:

```c
/* once per frame, on one thread: camera, lights and fog in ctx; particles sorted */
r3_emitter_prepare(&ctx, &fire);

/* the threads share these out (any order, any thread), then wait for each other */
r3_prepare_mesh(&ctx, &level, &identity, level_vertices);

/* on thread i of n */
r3_context band = ctx;                           /* same buffers, camera, lights and fog */
band.scratch = my_scratch[i];
r3_set_band(&band, height * i / n, height * (i + 1) / n);
r3_clear(&band, sky);                            /* clears only the band's rows */
r3_draw_prepared_mesh(&band, &level, level_vertices);   /* only reads the vertices */
r3_draw_shadow_volume(&band, &crate, &crate_matrix, &band.lights[0], 40.0f);
r3_apply_shadows(&band);
r3_emitter_draw_prepared(&band, &fire);          /* reads the particles, does not sort them */

/* after all threads: */
ctx.blend_phase = band.blend_phase;              /* every band ends on the same phase */
```

Every pixel is worked out the same way whichever band it is in, so the threads together give byte for byte the
picture of one thread; `tests/test_bands.c` checks it on a scene with every feature, with meshes drawn by every
band and prepared once. (`r3_draw_mesh` works in bands too, but then every band transforms all vertices again.)
In the Windows demo (16 threads, 8 cores) a frame takes 3.3 times less at 320 x 180 and 5.4 times less at
1920 x 1080 than on one thread. Meshes are shared out whole, so the biggest one sets how short the vertex phase can
get. The demo's `main.c` has the whole thing with Win32 threads.

## Normal maps

Normal mapping rides on the per-vertex lighting instead of replacing it. Each vertex splits its light into the
ambient and the diffuse part and works out where the diffuse light comes from in the surface's own frame; each
pixel then scales the diffuse part by `n . L / L.z` for its normal. A flat normal map gives exactly the unmapped
picture, and meshes without a normal map draw as before, at the same speed; a normal-mapped mesh costs about
1.6 times a plain one per pixel.

```c
static int8_t xyz[64 * 64 * 3];
static float tangents[MAX_VERTICES * 4];
r3_normal_map bumps;
r3_normal_map_from_height(&bumps, xyz, height_pixels, 6, 6, 3.0f); /* or r3_normal_map_from_rgb(...) */
r3_mesh_build_tangents(&mesh, tangents);
mesh.normal_map = &bumps;
mesh.tangents = tangents;
```

The normal map is read with the texture's coordinates, at its own size. Its y axis points to the top of the
image (the OpenGL / Blender convention); `r3_normal_map_from_rgb(..., green_down = 1)` takes DirectX-style maps.
Mirrored UVs are handled.

## Sprites and particles

`r3_draw_sprites` draws camera-facing squares (position, size, tint, opacity) with any blend mode. On top of it,
`r3dsr_particles.h` simulates emitters - rate or bursts, a start box and a launch cone, speed and life ranges,
gravity, drag, size, colour and alpha from birth to death - in arrays the caller provides:

```c
static uint16_t disc_texels[32 * 32];
static uint8_t disc_alpha[32 * 32];
static r3_particle particles[300];
static r3_sprite sprites[300];
r3_texture disc;
r3_particle_disc(&disc, disc_texels, disc_alpha, 5, 0.0f);   /* a soft white dot */

r3_emitter_desc fire = { 0 };
fire.rate = 180;  fire.direction = r3_vec3_make(0, 1, 0);  fire.spread = 0.35f;
fire.speed_min = 0.8f;  fire.speed_max = 1.6f;  fire.life_min = 0.5f;  fire.life_max = 1.0f;
fire.size_start = 0.45f;  fire.size_end = 0.08f;  fire.alpha_start = 1;  fire.alpha_end = 0;
fire.color_start = r3_vec3_make(1, 0.85f, 0.35f);  fire.color_end = r3_vec3_make(1, 0.2f, 0);
fire.texture = &disc;  fire.blend = R3_BLEND_ADD;

r3_emitter emitter;
r3_emitter_init(&emitter, &fire, particles, sprites, 300, 1234);
/* each frame */
r3_emitter_update(&emitter, dt);
r3_emitter_draw(&ctx, &emitter);   /* ALPHA emitters are sorted far to near here */
```

Particles are unlit: their colour is their tint. The same seed and time steps give the same particles.

Big soft particles - smoke, dust, steam - can be drawn at half resolution: a quarter of the pixels, where dozens of
layers stack up. `r3_draw_sprites_lowres` (and `r3_emitter_draw_lowres`) blends them into a buffer of the caller's,
one pixel per 2 x 2, with more precision than the screen has, then lays it over the frame, dithered once. Pixels in
front of every sprite in their 2 x 2 keep their colour, so walls and grates in front of the smoke stay sharp; the
smoke itself gets a little blockier. In the showcase the frame takes about 16% less time with it.

```c
static uint16_t smoke_buffer[R3_LOWRES_SPRITE_BUFFER(WIDTH, HEIGHT)];
r3_emitter_draw_lowres(&ctx, &smoke, smoke_buffer);
```

## Lines and wireframes

```c
r3_line_style style = { 0 };                                /* opaque, depth tested, writes depth */
style.color = r3_rgb565(90, 255, 160);
r3_draw_mesh(&ctx, &mesh, &model_matrix);
r3_draw_mesh_wireframe(&ctx, &mesh, &model_matrix, &style); /* its edges on top of it */

r3_vec3 axes[6] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, { 0, 0, 0 }, { 0, 0, 1 } };
style.always_visible = 1;                                   /* through everything, writes no depth */
r3_draw_lines(&ctx, axes, 3, &style);                       /* world space, two points per line */

r3_draw_line_2d(&ctx, 10, 10, 200, 40, r3_rgb565(255, 255, 255), 255);   /* pixels, like r3_fill_rect */
```

Lines are one pixel wide and unlit, fade into the fog like meshes, and take the same blend modes (`blend` and
`transparency` in `r3_line_style`; ALPHA and ADD lines write no depth). A 3D line covers one pixel per column (per
row when steeper than 45 degrees) and leaves out the pixel at its far end, so lines that continue one another and
the edges of a polygon draw each corner once.

A wireframe is drawn over its mesh or on its own. Edges of triangles facing away are left out unless
`style.back_faces` is set; on their own, without the mesh, nothing hides the far side's edges that do face the
camera. An edge stays on top of its own surface even at a grazing angle: the fill wrote each pixel's depth at its
centre, up to half a pixel from the line, so each edge is tested against its triangles' depth at that centre, not
its own. Other lines win only a near tie (1/128 of the depth): a line drawn onto a surface seen at a grazing angle
breaks up, so lift it a little or make it `always_visible`. Without adjacency (`r3_mesh_build_adjacency`) an edge
that two triangles share is drawn twice, which shows on ALPHA and ADD wireframes. `r3_draw_prepared_mesh_wireframe`
reads the vertices of `r3_prepare_mesh`, for drawing in bands. In the Windows demo (X key) the wireframe over the
whole level, 11 000 triangles, adds about 1.3 ms to a frame at 320 x 180 on one thread, and 0.6 ms on 16.

## Edge anti-aliasing

```c
static int32_t adjacency[3 * TRIANGLES];
static r3_mesh_edge edges[3 * TRIANGLES];
r3_mesh_build_adjacency(&mesh, adjacency);                  /* once, at load */
mesh.edge_count = r3_mesh_build_edges(&mesh, edges);
mesh.edges = edges;

/* every frame: the opaque meshes, r3_apply_shadows, then */
memcpy(opaque_frame, color, sizeof opaque_frame);           /* what every blend reads */
r3_smooth_mesh_edges(&ctx, &mesh, &model_matrix, opaque_frame);
/* ... and only then sprites, glass and the rest */
```

The jagged steps of a software renderer sit on the edges of triangles, and the renderer knows exactly where those
are. So instead of filtering the whole picture (FXAA and its kin, which here cost a whole frame again and blur the
textures), `r3_smooth_mesh_edges` walks the edges that show, like a wireframe: one pixel per column (per row, when
steeper than 45 degrees), the one nearest the edge, blended with its neighbour across the edge by the share of the
pixel that lies past it. For a straight edge that is the exact coverage of a box filter. It is depth tested like a
wireframe edge, so hidden edges change nothing, and it writes no depth. The idea is Emil Persson's GPAA tech demo.

`r3_mesh_build_edges` lists, once per mesh, the edges that can show: where two triangles meet in one plane there is
nothing to smooth, and where they share their normals (a smooth model like Suzanne) only the silhouette shows. In
the showcase that leaves 1 012 of the level's edges, and the pass adds about 0.25 ms to its 3.3 ms frame (8%):
the triangles facing away are judged in the mesh's own space, so only the edges that show are transformed.
`r3_smooth_prepared_mesh_edges` reads the vertices of `r3_prepare_mesh` instead.

Every blend reads the frame as it was before the pass (`source`, the caller's copy), so an edge two meshes both
have - a wall's border where it stands on the floor - is smoothed once, and the order does not matter. In bands:
each band copies its own rows into the copy after its opaque meshes, the threads wait for each other, then each
smooths its band; the pixels are those of one thread. `NULL` reads the colour buffer itself, which saves the copy
on one thread at the price of blending such shared edges twice. Edges of alpha-cut texels (a grate's bars) are
not geometry and stay as the mipmaps leave them; things thinner than a pixel stay broken up.

## UI

`r3dsr_ui.h` is an immediate-mode UI drawn after the 3D scene. Widgets are called every frame and answer at once;
nothing is allocated.

```c
r3_ui ui;
r3_ui_init(&ui, &ctx, 2);                       /* scale 2: every font pixel 2 x 2 */
/* each frame, after drawing the scene: */
r3_ui_begin(&ui, &input);                       /* the pointer, the wheel, the actions pressed and held, dt */
r3_ui_panel_begin(&ui, "Options", 20, 20, 200, 0);
if (r3_ui_button(&ui, "Resume")) paused = 0;
r3_ui_checkbox(&ui, "Shadows", &shadows);
r3_ui_slider(&ui, "Volume", &volume, 0.0f, 1.0f);
r3_ui_panel_end(&ui);
r3_ui_text(&ui, 4, 4, r3_rgb565(255, 230, 90), "%d fps", fps);
r3_ui_end(&ui);
```

The mouse clicks on release (press and release on the same widget). The game turns its keys and gamepad buttons
into actions, `R3_UI_NAV_UP` ... `R3_UI_NAV_TAB_NEXT`, in `input.pressed` (this frame) and `input.held` (down);
held directions repeat, after 0.4 s every 0.08 s. The directions move a focus to the nearest widget that way, in
lines, grids and across panels, and wrap round; CONFIRM presses it; left and right change sliders, checkboxes and
choices; the shoulders change tabs; CANCEL goes back. Moving the mouse hides the focus, and the next press only
shows it again. Widgets are known by their label: `"Play##2"` shows "Play" but is a different button from
`"Play##1"`. Colours, padding and panel transparency are in `ui.style`.

Text is UTF-8, in two built-in pixel fonts (a small one, the default, and a large one for titles) with ASCII,
Latin-1, Latin Extended-A, typographic quotes and dashes and the euro, so "Beállítások" and "Hangerő" come out
as written. `r3_ui_print` sets text with a font, size, alignment, word wrapping and a shadow or outline;
`tools/make_font.py --ttf` turns a TrueType font into another font header.

A menu designed for one resolution is drawn at others with `r3_ui_virtual`: positions and sizes are then pixels
of the design, put on the screen at the largest whole multiple that fits and centred, so a 640 x 360 menu is 3x
on 1920 x 1080, every pixel sharp. `r3_ui_anchor` places HUD text at the corners and edges of the screen less a
safe margin (5%, for TVs); `r3_ui_row` and `r3_ui_grid` set widgets side by side; `r3_ui_push_id` tells a list
of same-labelled buttons apart.

```c
r3_ui_virtual(&ui, 640, 360);                   /* once: the design resolution */
r3_ui_panel_begin(&ui, "Pályák", 220, 60, 200, 0);
r3_ui_grid(&ui, 4, 0, 30);                      /* four to a line, 30 pixels high */
for (int i = 0; i < 12; i++) {
    r3_ui_push_id(&ui, i);
    if (r3_ui_button(&ui, unlocked[i] ? names[i] : "Zárva")) start_level(i);
    r3_ui_pop_id(&ui);
}
r3_ui_panel_end(&ui);
```

Menus of several screens keep them on a stack: `r3_ui_screen_push` opens one, CANCEL (or `r3_ui_screen_pop`)
goes back to the one under it with the focus where it was left. A modal window, opened with `r3_ui_modal_open`,
dims the screen behind it and keeps the focus and the mouse to itself until CANCEL or `r3_ui_modal_close`.
`r3_ui_list_begin` scrolls what follows in a box, by the wheel or by following the focus; `r3_ui_describe` gives
the next widget a line that `r3_ui_description` returns while it has the focus.

```c
switch (r3_ui_screen(&ui)) {                    /* r3_ui_screen_push(&ui, MAIN) once, at the start */
case MAIN:
    r3_ui_panel_begin(&ui, "Főmenü", 220, 90, 200, 0);
    if (r3_ui_button(&ui, "Beállítások")) r3_ui_screen_push(&ui, SETTINGS);
    if (r3_ui_button(&ui, "Kilépés")) r3_ui_modal_open(&ui, "Kilépés##quit");
    r3_ui_panel_end(&ui);
    break;
case SETTINGS:
    r3_ui_panel_begin(&ui, "Beállítások", 170, 30, 300, 0);
    r3_ui_tabs(&ui, tabs, 3, &tab);
    r3_ui_describe(&ui, "A kép felbontása");
    r3_ui_choice(&ui, "Felbontás", resolutions, 3, &resolution);
    r3_ui_slider_int(&ui, "Hangerő", &volume, 0, 10);
    if (r3_ui_button(&ui, "Vissza")) r3_ui_screen_pop(&ui);
    r3_ui_panel_end(&ui);
    break;
}
if (r3_ui_modal_begin(&ui, "Kilépés##quit", 200)) {
    r3_ui_label(&ui, "Biztosan kilépsz?");
    r3_ui_row(&ui, 2, NULL);
    if (r3_ui_button(&ui, "Igen")) quit = 1;
    r3_ui_default_focus(&ui);                   /* the window opens on "Nem" */
    if (r3_ui_button(&ui, "Nem")) r3_ui_modal_close(&ui);
    r3_ui_modal_end(&ui);
}
```

The look can come from a texture instead of the colours: `ui.style.skin` names the pictures, each a part of a
texture (an atlas), and most are nine-slice frames whose corners keep their size, edges stretch one way and
middle both ways. The panel, its title, widgets at rest, under the mouse and held, the chosen tab, the fill of
sliders and bars, the focus (its middle left out) and the tick each take one; a part with no texture keeps its
colour. `r3_ui_image` puts a picture in the panel, `r3_ui_button_icon` a picture before a button's label, and
`r3_ui_draw_picture` and `r3_ui_draw_frame` draw anywhere. Under them is `r3_draw_image`, which stretches any
part of a texture over a rectangle of the screen, nearest texel, with a tint and alpha.

```c
static const r3_ui_skin skin = {
    .panel  = { { &atlas, 0, 0, 16, 16 }, 4, 4, 4, 4 },    /* texels 0..15; corners 4 texels on every side */
    .widget = { { &atlas, 32, 0, 16, 16 }, 3, 3, 3, 3 },
    .focus  = { { &atlas, 48, 16, 16, 16 }, 4, 4, 4, 4 },
    .check  = { &atlas, 0, 32, 7, 7 },                     /* a plain picture */
};
ui.style.skin = &skin;                          /* NULL: the colours, as before */
r3_ui_button_icon(&ui, &play_icon, "Resume");   /* r3_ui_picture play_icon = { &atlas, 8, 32, 8, 8 } */
r3_draw_image(&ctx, &atlas, 8, 32, 8, 8, 100, 50, 32, 32, 0xFFFF, 255);   /* the same icon, 4x, by hand */
```

![The pause menu in a skin of its own: stone and brass frames, ember-coloured slider fills, a gold focus ring,
ticks and icons from a 64 x 64 texture](docs/images/ui_skin.png)

For the HUD, `r3_ui_bar` fills a bar and, given a key, leaves what it just lost in `style.trail` for half a second
before it drains (the damage a health bar shows); `r3_ui_counter` puts an icon before a number; `r3_ui_notify`
queues a notice that `r3_ui_notices` shows for three seconds at a point of the safe area; `r3_ui_hints` draws a line
of button hints. `r3_ui_binding` is a key binding that, chosen, waits for the next key the game sees. The UI plays
no sound itself: each frame it lists what happened (`ui.events`: the focus moved, the mouse came onto a widget, a
press, a change, back, an action that did nothing), and `r3_ui_event_count` asks for one kind. With
`style.animations = 1` widgets fade in and out under the focus, flash when pressed, screens slide in and notices
slide out; off, the default, every frame is what the input made it.

```c
if (r3_ui_binding(&ui, "Jump", key_name(keys.jump)))  /* inside a panel; 1 while it waits */
    if (key_pressed) { keys.jump = key_pressed; r3_ui_binding_done(&ui); }
/* the HUD, after the panels */
r3_ui_bar(&ui, "health", 8, 8, 100, 6, hp / 100.0f, r3_rgb565(220, 50, 40));
r3_ui_counter(&ui, &coin, 632, 8, R3_UI_RIGHT, "x %d", coins);
if (picked_up) r3_ui_notify(&ui, "Picked up %d coins", picked_up);
r3_ui_notices(&ui, R3_UI_TOP_CENTER, 0, 0, 110);
r3_ui_hints(&ui, hints, 2, R3_UI_BOTTOM_CENTER, 0, 0);   /* { icon, key, text }: { &a_button, NULL, "Change" } */
r3_ui_end(&ui);
if (r3_ui_event_count(&ui, R3_UI_EVENT_PRESS)) play(click);
if (r3_ui_event_count(&ui, R3_UI_EVENT_BLOCKED)) play(knock);
```

![A HUD over the key bindings: a health bar with the damage just taken still pale, a stamina bar, two notices,
counters with icons, one binding waiting for its key, and button hints](docs/images/ui_hud.png)

## Loading models

Every loader reads a memory buffer, reports failures in `r3_load_params.error` and returns geometry in engine
space: Y up, counter-clockwise front faces, texture row 0 at the top. Textures come from a callback, once per
material, which may also choose the material's blending and normal map:

```c
static const r3_texture *resolve(void *user, r3_material *material)
{
    return find_my_texture(material->texture_file ? material->texture_file : material->name);
}

r3_load_params params = { resolve };
r3_model model;
if (r3_load_obj(&model, obj_text, obj_size, mtl_text, mtl_size, &params)) {
    for (int i = 0; i < model.mesh_count; i++) r3_draw_mesh(&ctx, &model.meshes[i], &matrix);
    r3_model_free(&model);
}
```

- **OBJ** (`r3_load_obj`): one mesh per material, polygons fanned, negative indices, smooth normals where the
  file has none. `d` / `Tr` below 1 make a material translucent; `map_d` and `map_Bump` reach the resolver as
  `alpha_file` and `normal_file`.
- **Quake `.map`** (`r3_load_map`): brushes become polygons by plane clipping, grouped per entity and material;
  `r3_map_value` and `r3_map_point` read the entities. Tool textures (`clip`, `trigger`, `nodraw`...) are hidden,
  textures named `{...` are alpha cut (the Half-Life convention), and `params.subdivide` cuts faces into cells so
  the vertex lighting has vertices to work with. One map unit is 1/32 of an engine unit unless `params.scale`
  says otherwise.
- **IQM** (`r3_load_iqm`): joints, animations, four influences per vertex. Each animated copy is an instance:

```c
r3_skin skin;
r3_load_iqm(&skin, data, size, &params);
r3_skin_instance hero;
r3_skin_instance_init(&hero, &skin);

r3_skin_sample(&hero, r3_skin_find_animation(&skin, "idle"), seconds);
r3_skin_apply(&hero);
for (int i = 0; i < skin.model.mesh_count; i++) r3_draw_mesh(&ctx, &hero.meshes[i], &matrix);
```

The loaders allocate through `R3DSR_REALLOC` / `R3DSR_FREE` (`realloc` and `free` by default); define both when
compiling the loader files to use your own heap. Binary input is read byte by byte, so files load the same on
big-endian CPUs and on those that fault on unaligned access.

## Performance

Version 0.2.0 draws the showcase frame in 3.3 ms instead of 5.25 ms on one core, 37% less, and the Win32 demo
6 to 13% faster on one thread, more at higher resolutions. Four of the five changes keep every pixel the same; the
fifth draws smoke at half resolution (`r3_draw_sprites_lowres`). Eleven ideas from the demoscene and classic
software renderers were tried along the way, each one measured; those that did not pay off were left out.

[<img src="docs/images/performance_0.2.0.jpg" width="420" alt="R3DSR 0.2.0 performance: the showcase frame 37%
faster step by step, the Win32 demo by resolution, and the eleven ideas tried, kept or dropped">](docs/images/performance_0.2.0.jpg)

## Tests

`ctest` runs fifteen programs: the loaders against real exporter files plus fuzzing, blending and particles,
normal mapping against plain Lambert, mipmap building and which level each surface reads, bilinear filtering
where a texture is magnified and nowhere else, fog in every blend mode
and across a slanted wall, the pixels of lines and wireframes with their clipping and depth tests, edge
anti-aliasing against the coverage worked out by hand, the far plane
and thousands of meshes under random matrices drawn with and without their bounds, a full scene
drawn in bands against the same scene drawn whole, every UI widget by mouse and by keys, the fonts and text setting,
a 640 x 360 menu drawn at 1920 x 1080 against the same menu at 1x, and a whole menu (settings with tabs, a
scrolling list, back, quitting through a confirmation window) walked with nothing but gamepad actions, and images
against the texel each pixel should read, with skinned menus drawn in bands, and the HUD: the events of each
action, bars and their trail frame by frame, notices, hints, key bindings, animations against the same frames
without them, and thousands of random frames. Their expected values are worked
out by hand, not recorded from the renderer, and each test was checked by breaking the code it guards. To check
the IQM conventions against the IQM project's own sample, download `mrfixit.iqm` from the
[IQM repository](https://github.com/lsalzman/iqm/tree/master/demo) and configure with
`-DR3DSR_TEST_IQM=path/to/mrfixit.iqm`.

## License

R3DSR is free for noncommercial use under the [PolyForm Noncommercial License 1.0.0](LICENSE): personal projects,
study, research, hobby and amateur work, and use by charities, schools, public research and government
institutions. Any commercial use, such as a game or app that is sold or earns money, the firmware of a device that
is sold, or paid work for a client, needs a commercial license: see [COMMERCIAL.md](COMMERCIAL.md).

With every copy you pass on, keep the copyright notice in the sources, and include the license (or its URL) and
this line:

```
Required Notice: Copyright (c) 2026 PapaiArt (https://github.com/Papaiart)
```

Earlier versions were released under the BSD 2-Clause License: everything up to and including commit `a21d97c`
(version 0.2.0 included). Copies received under that license keep it; everything after that commit is under the
terms above.

The files in `tests/assets` come from other tools and are described in [tests/assets/README.md](tests/assets/README.md).
