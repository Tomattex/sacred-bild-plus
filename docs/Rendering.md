# Rendering

How SacredBild draws the game, and what it measures. The settings named here are in
[`SacredBild.ini`](Configuration.md).

## Direct3D 9Ex backend

`src/ddraw9/`: DirectDraw 7 and Direct3D 7 implemented on Direct3D 9Ex, for the subset Sacred uses (windowed swap
chain, one render target with z-buffer, managed textures, system memory surfaces for GDI text, the fixed-function
device). Both APIs are fixed-function with the same vertex formats and render states, so device calls translate
almost one to one. Frames are presented with the flip model (the blit model with `VSync=0`, which is not held to
the refresh rate; `MaxFrameLatency`), and the per-call layers of Windows' Direct3D 7 runtime and DDrawCompat are
gone. Anything the backend doesn't implement is logged once (`Direct3D 9 backend: not supported: ...`).

The backend runs on any `d3d9.dll`: `[DDraw] D3D9`, else a `d3d9.dll` next to the game exe (e.g.
[DXVK](https://github.com/doitsujin/dxvk)'s 32-bit one), else Windows' own. `SacredBild.log` names the one in use
(`Direct3D 9: using ...`).

With `[DDraw] Backend=chain`, SacredBild loads [DDrawCompat](https://github.com/narzoul/DDrawCompat) behind itself
(`SacredBild\DDrawCompat.dll`), or Windows' own `ddraw.dll` without it (whose Direct3D 7 runtime refuses render
targets over 2048 pixels; SacredBild works around that). SacredBild's own screens (the controller's Options, button
prompts) need the Direct3D 9 backend.

## Movies through Media Foundation

`[DDraw] MediaFoundation`, always with the Direct3D 9 backend: the game decodes its WMV movies with DirectShow into
DirectDraw surfaces, which needs a real DirectDraw, and its loop stops processing window messages. SacredBild plays
them with the Media Engine instead (audio included), draws them over the whole screen with their aspect ratio kept,
and keeps the window responsive; ESC, space and mouse buttons skip as before. Where the Media Engine is missing
(Windows 7, N editions) or can't play a movie (Wine), they are decoded with the game's DirectShow streams into a
system memory surface of Windows' own DirectDraw instead, and drawn the same way (`[Debug] MovieFallback`).

## Batched world rendering

The world view issues thousands of small sprite and ground draws per frame (almost 10,000 zoomed out at 1920x1200).
SacredBild records state changes instead of applying them and merges consecutive draws that end up with the same
state into one call; small textures are copied into shared atlas pages so draws with different textures merge as
well (`[Render] Batch*`, `Atlas*`). The particle sprites of spells and hits and the sparkles of items on the ground
are 3D quads drawn one by one (1,500 to 3,000 per frame in a big fight or with loot around): they are moved to world
space on the CPU and merge the same way (with loot on the ground ~4,200 submitted draws per frame became ~1,100).
The sparkles of an item reach the batcher in one call per texture instead of ~40 (1600x900, ~250 items: ~13,000 ->
~4,700 calls per frame, ~117 -> ~122 fps).

## Ground kept on the GPU

Every frame the game rebuilds a quad for each visible ground tile and each of its blend layers (2560x1440 zoomed
out: ~4,000 tiles and ~7,000 layers, about a third of the world view's time) and draws them through the batcher.
A tile's quad only depends on the tile and on the camera, which moves the whole ground at once. With
`[Render] GroundMesh`, each loaded sector keeps its tiles in vertex buffers, filled once as tiles come into view, and
a vertex shader places them on the screen where the game would have drawn them: a few draws per sector and pass. The
ground textures are copied into atlas pages of their own. Tiles that change are noticed when they are walked over,
and their sector is built again. The water and lava tiles, objects and characters are drawn as before (Direct3D 9
backend only; idea from the [SacredEngineRemake](https://github.com/Aytackydln/SacredEngineRemake), which composes
each sector's terrain once).

At night, at dusk and in dungeons the game asks for the light at each corner of each tile and layer it draws. The cached
ground is drawn as by day there and multiplied by that light in one draw, a diamond for each tile (`src/game/ground_light.*`):
the same picture, 206 -> 237 fps in a village at night (1280x768, zoomed out).

## Zoom without seams and shimmer

The world's images lie side by side on sheets of 256x256 texels: sprites in square pieces of 64 texels and less without
a gap, ground tiles in diamonds with one gray or black texel between them. The game samples each pixel at its corner,
right on the edge between two texels at zoom 1. At other zooms a pixel at the edge of a piece now and then read the image
next to it (a line between two pieces, dots along the tiles), and since the camera's steps are fractions of a pixel
then, other texels were doubled or left out with every step. `src/game/world_align.*` moves everything the world view
draws by the same part of a pixel each frame: half a pixel, so that pixels sample at their middle, and with
`TextureFilter=Point` what the camera's way since the last zoom change lacks to whole pixels, so the picture moves as one
piece. The sprite pieces' texture coordinates are pulled in by 0.05 texels and the ground tiles' put into the middle of
their diamonds. Between two camera steps at zoom 0.86, 92,656 of 520,000 pixels changed before and 5,848 after (the
hero's own animation); no measurable cost.

## Antialiasing (SMAA)

The game has no antialiasing: its `FSAA_FILTER` option (Options, `Settings.cfg`) only pulls sprite texture coordinates
in by a fraction of a texel (`0x62E410`, `0x62FF60`) so bilinear filtering doesn't bleed at their edges, and stays as
it is. With `[Render] SMAA`, the backend runs [SMAA](https://github.com/iryoku/smaa) 1x (`src/ddraw9/smaa.*`, the
reference shader at shader model 3) after the world view and before the interface: the frame is copied into a texture,
edges are found by luma, blending weights come from SMAA's area and search textures, and the blend writes back into
the frame, in linear light where the GPU can read and write sRGB. The interface drawn afterwards stays sharp.

## Textures of 3D models

`src/ddraw9/model_texture.*`: 1,014 of 1,021 textures looked at have 4 bits a color, and the game makes one size of each. A model
is drawn with a copy in 32 bits, each pixel evened with the neighbors that are one step of a color apart, and with three smaller
sizes (weighted by alpha), made on a thread. Ground and sprites keep the game's: their dark detail is one step apart too.

## Lights

The game keeps as many lights as the device reports and puts an older one out when they are full. The backend reports 32 and chooses
for each model the sun and the nearest ones, 8 in all (`Device::drawLights`).

Few spells have such a light (of the battle mage's only the fireball); the others are nothing but sparks. So the ground takes its color
from the sparks (`src/game/spark_light.*`): each quad that is added to the picture gives its texture's mean color times its corners', the
more the larger and the nearer to the ground it is. What is laid over the picture (smoke, blood, the ring under the hero) gives none,
except green fumes, which are poison. The point lights join the same sum. It is gathered in squares of 40 units of the models' plane,
spread over 5 of them, follows within a tenth of a second and never passes a limit, however many sparks there are.
An item's glow is a thin line on one blade and a large spot on another, so what is drawn for one item (or for a torch's flame) counts as one
light, always as strong, in the glow's color; a little stronger for blue and violet, which look darker.
`src/game/spell_lights.*` draws it twice, each time as what is there times 1 and the light: most of it on the ground, before the objects
(with the last frame's light and camera, moved to the present view), and a little over the whole world. Drawn over everything alone, it
turned the effects themselves white.

## Characters animated on the GPU

Granny skinned every character and its shadow on the CPU each frame (a fifth of the render thread zoomed out). With
the Direct3D 9 backend, a vertex shader does that from meshes kept on the GPU and lights them as Direct3D 7 did
(2560x1440 zoomed out: 94 -> 132 fps; `[Render] GpuSkinning`, `OffscreenPoses`). The animation update runs on a
worker thread (`AsyncAnimation`); with `AnimationThreads` its biggest part, sampling every character's animations,
is split by character over several threads (2560x1440 zoomed out: walk 2.1 -> 0.6 ms, ~150 -> ~200 fps;
`[Debug] AnimationCheck` compares it with one thread). So is posing the skeletons afterwards, which matters with loot
on the ground: every item has a skeleton of its own (~400 in the list, ~300 posed per frame), and the render thread
waited ~0.6 ms per frame for the update; ~0.1 ms with the threads (1600x900, ~250 items: ~117 -> ~129 fps).

## Diagnostics

Optional per-second frame stats (`[Debug] D3DStats`: draw calls, texture switches, unique textures, time spent in
the world renderer, UI, flip and inside Direct3D, what ended each batch, texture memory) and an optional sampling
profiler (`[Debug] Profiler`).

When the game or its gameserver crashes, a minidump goes next to the exe (`SacredBild-crash-*.dmp`,
`SacredBild-server-crash-*.dmp`; `[Debug] CrashDump`) and the log names the exception and where it happened.
When it hangs instead, a small one of the hanging process goes there too (`SacredBild-freeze-*.dmp`, `freeze_watch.cpp`).
