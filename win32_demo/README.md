# R3DSR Windows demo

A real-time, interactive scene in a plain Win32 window that shows what the R3DSR software renderer can do. It is
a separate project: it uses the engine only through its public headers and links `r3dsr::model`, the way an
application would.

What it shows:

- a level loaded from a Quake `.map` (Valve 220), with normal-mapped brick, floor tiles and stone pillars
- Blender's Suzanne loaded from an OBJ, turning on its pedestal, with per-vertex lighting
- stencil shadow volumes from the crate and a floating cube, cast by the flickering fire
- fire, sparks (additive) and smoke (alpha-blended) particles
- an alpha-cut grate and alpha-blended glass
- mipmaps on every texture, normal map and the particles, so distant walls and floors do not shimmer; the grate
  keeps its bars in the distance (its levels are built for its alpha cut)
- distance fog: a night haze the far walls fade into, while the fire and sparks fade out of it instead of
  lighting it up; its distance is on a slider, and the far plane follows it, so nothing past the fog is drawn
- meshes out of view skipped whole by their bounding spheres: the crate, the floating cube, Suzanne and the level's meshes
- dynamic lights: the fire, an orbiting blue lamp, moonlight and a lantern that follows the camera
- bilinear filtering (B, off by default): walls and floors up close blend their texels and their normal
  maps instead of showing blocks; the rest of the scene stays nearest
- the immediate-mode UI (UI3DSR), usable with the mouse or the keyboard
- a wireframe over the whole scene (X), with the point lights marked by crosses seen through the walls
- edge anti-aliasing (G, on by default): the silhouettes and creases of the level, Suzanne and the cubes blended
  by each edge pixel's coverage, textures left sharp. With threads, every band copies its rows of the opaque
  frame, the bands wait for each other, then each smooths its own, with the same pixels as one thread. On one
  thread it adds about 0.2 to 0.3 ms to a frame at 320x180 to 960x540
- the internal resolution, switchable while the demo runs, from 320x180 up to 1920x1080
- every core drawing: the threads share the vertex work of the frame, then each draws a band of rows, with the
  same pixels as one thread (3.3 times faster at 320x180, 5.4 times at 1920x1080 on 8 cores / 16 threads)

With vsync on (the default) the demo draws one frame per display refresh and sleeps the rest of the time:
`DwmFlush` waits for the desktop compositor, which runs in step with the display; where it does not run, a
timer keeps to the refresh rate. Switch it off to see how fast the renderer goes.

The RGB565 colour buffer goes straight to the window through GDI (`StretchDIBits` with `BI_BITFIELDS`), with no
conversion pass.

## Build and run

```powershell
cmake -S win32_demo -B win32_demo/build
cmake --build win32_demo/build --config Release
win32_demo/build/Release/r3dsr_win32_demo.exe
```

The panels are [UI3DSR](https://github.com/Papaiart/ui3dsr)'s, which CMake downloads the first time it configures
(the commit set in the engine's `CMakeLists.txt`, checked against its hash), so that configure needs the internet;
to use a copy you already have instead, add `-DFETCHCONTENT_SOURCE_DIR_UI3DSR=path/to/ui3dsr`.

The build copies the level and the model from the engine's `examples/assets` and `tests/assets` into an
`assets` folder next to the exe. `R3DSR_ROOT` (CMake cache variable) points at the engine folder, so this folder
can also live anywhere else.

## Controls

| Key | Action |
|---|---|
| F1 | Show or hide the panels |
| Right mouse + move | Look around (stops the camera tour) |
| W A S D, Q E, wheel | Fly (hold Shift to go faster) |
| 1 to 6 | Resolution: 320x180, 480x270, 640x360, 960x540, 1280x720, 1920x1080 |
| N / M / B / F / J / V / H / P / L / T / X / G | Normal maps / mipmaps / bilinear filtering / fog / threads / vsync / shadows / particles / lantern / camera tour / wireframe / edge anti-aliasing |
| Arrow keys, Enter | Move between and change the UI widgets |
| F12 | Save a BMP screenshot next to the exe |
| Esc | Quit |

## Benchmark

`r3dsr_win32_demo.exe --capture` opens no window. It renders the same tour frame at every resolution, on one thread
and on all of them, then writes `capture_<w>x<h>.bmp` and `capture.txt` next to the exe: milliseconds per frame
both ways, and whether the two frames have the same pixels. Add `--no-edge-aa` to start (or capture) with the edge
anti-aliasing off, and `--bilinear` to start with bilinear filtering on.
