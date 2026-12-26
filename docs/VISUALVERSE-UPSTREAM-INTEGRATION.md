# Using the upstream BubuOS files in VisualVerse

This guide is based on the supplied BubuOS(1).rar archive. It contains the
upstream public shader/demo project, not the original BubuOS Windows-shell source.

## Archive contents and how we use them

| Path | Purpose | VisualVerse use |
|---|---|---|
| shader/glass.hlsl | Direct3D 11 HLSL liquid-glass shader | Compile as VS 5.0 and PS 5.0 |
| examples/web.html | Minimal WebGL 2 demo | Reference for shader parameter packing and preset values |
| docs/glass.js | Generated WebGL shader translation | Browser demo only; not the native D3D shader |
| docs/screenshot.jpg | Full original BubuOS desktop screenshot | Private layout reference, not a release asset |
| docs/readme/control-center.jpg | Control Center reference | Guides our own control tiles and sliders |
| docs/readme/widgets.jpg | Clock, calendar and weather widget reference | Guides our own widget layout |
| docs/readme/spotlight.jpg | Spotlight calculation/search reference | Guides our own search UI |
| docs/BackgroundVideo.mp4 | Upstream demo video | Not covered by the shader MIT licence |
| docs/BubuOS-Setup.exe | Original closed-source installer | Not source code; do not repackage as VisualVerse |

The upstream README states that the original BubuOS app source is not public.
The upstream NOTICE says the MIT licence covers shader/, examples/, tools/,
docs/glass.js and docs/index.html, but excludes the app/installer, background
video and app screenshots. Retain LICENSE and NOTICE.md when redistributing
shader material. Do not bundle the screenshots or original installer in
VisualVerse releases.

## Composition reference from the supplied desktop screenshot

The reference shows:
1. A full-screen wallpaper as the desktop base.
2. A slim, full-width menu/status bar attached to the top edge.
3. Clock, calendar and weather widgets grouped on the upper-left.
4. Network/media/connectivity/display/audio controls at the upper-right.
5. A wide, low-profile Dock centred near the bottom edge.
6. Glass surfaces that preserve wallpaper colour and bend the rim; they are
   not solid white rounded rectangles.

VisualVerse must use its own wallpaper, icons, labels and interactions. The
upstream screenshot is a design reference, not an asset to copy into releases.

## Native shader contract

From the upstream README and examples/web.html:
- Compile shader/glass.hlsl: VSMain as vs_5_0, PSMain as ps_5_0.
- Bind the image behind the glass as a mipmapped texture at t0.
- Bind a linear clamp sampler at s0.
- Bind the eleven 16-byte vectors uA through uK as a constant buffer at b0.
- Bind the optional text SDF texture at t1 when drawing text-shaped glass.
- Use premultiplied alpha blending: ONE, INV_SRC_ALPHA.
- Scissor to the glass shape plus room for its shadow, then Draw(3, 0).
- The constant buffer is exactly 176 bytes.

The C++ layout contract is in src/graphics/GlassParams.h. Upstream demo values
are preserved in config/glass-presets.json.

## Exact demo presets

The source examples/web.html defines:
- clear slab: 420x150, radius 34, layer 8;
- light Dock: 560x72, radius 22, layer 1.3;
- menu: 240x320, radius 12, layer 2;
- Dock name bubble: 96x24, radius 12, layer 9.3.

These values are now recorded in config/glass-presets.json. They are reference
values for our renderer, not proof that the native shell is already using them.

## Current implementation status

The Actions workflow now compiles the upstream HLSL to Direct3D 11 bytecode
as a separate verified packaging step. This is the first real use of the
shader in the Windows build pipeline. The current shell UI still uses Win32/GDI;
the live desktop-capture texture, Direct3D renderer, premultiplied-alpha
composition surface and per-element shader draws remain to be implemented.
