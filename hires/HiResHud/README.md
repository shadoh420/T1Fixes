# HiResHud

HiResHud is a Tribes 1.40/1.41 plugin. It makes high resolution HUD, GUI and interior
images show at the stock size, with all their pixels.

## The problem

The game draws a 2D image at the size of its bitmap. HUDs and GUI controls also use the
bitmap size to put the image on the screen. Thus an image with 4 times the pixels shows 4
times larger, and in the wrong position.

Interiors (buildings, bridges, towers) divide the texture coordinates by the bitmap size.
Thus an interior texture with 4 times the pixels shows only its top left quarter, 4 times
larger. The wall shows the stock number of pixels and the wrong part of the image.

Shape skins (armor, vehicles) do not have this problem.

## What the plugin does

For each image in `HiResHud.txt` (the stock sizes of the images in the stock
`Interface.zip` and in each stock `*DML.zip`):

1. When the game loads the image, the plugin writes the stock size in the bitmap. All the
   game code then uses the stock size.
2. When the game makes the mipmaps of an interior texture, the plugin writes the real size
   for the duration of that step. The mipmaps thus have all the pixels.
3. When the game makes the OpenGL texture of the image, the plugin writes the real size
   for the duration of that step. The texture thus has all the pixels.

The plugin changes an image only if its width and its height are each a power of 2 times
the stock size (for example 4x, or 16x by 8x). For a different size, it writes a console
line and does not change the image.

The plugin loads nothing in advance and keeps nothing locked. It makes its code changes at
the first frame, on the game thread.

## Install

Put `HiResHud.dll` and `HiResHud.txt` in the `plugins` folder.

Do not put shape skins (`Entities.zip` images) in `HiResHud.txt`. DamageScale reads the
real skin width.

It works on both the 1.40 and the 1.41 exe (tested in the game on each). The plugin checks the
game's code, not its version number. On a `Tribes.exe` with different code it writes "not the expected Tribes.exe; off" in the console and does nothing.

## Test results

HUD: Raindance, a mod folder with 4x copies of all 533 `Interface.zip` images. The game
loaded 179 of them in the test, and the plugin changed these 179. The HUD area (170x120
pixels, 4 views) is the same as stock, pixel for pixel. The crosshair has the stock size and
position. With no plugin, the HUD shows 4 times larger. After `flushTextureCache()` (all
textures are made again) the HUD is the same as stock. (This HUD test used the build before
the mipmap step was added.)

Interiors: Raindance, a mod folder with 4x test copies of the 39 textures of the base
(`BETower2.dml`, `Esmall2.dml`). Each copy has a different color in each quarter and a line
at each stock pixel. With no plugin, each panel of the tower shows one color: one quarter of
the texture, 4 times larger. With the plugin, each panel shows all 4 colors, at the stock
scale, with 4 lines for each stock pixel. The result is the same after
`flushTextureCache()`, and after a disconnect and a new game (the game loads the textures
again and the plugin changes them again).

The same base with the Thumper Remains HD pack: the floor pad shows the full design at the
stock scale, also after `flushTextureCache()` and after a new game. With no plugin it shows
one corner of the design, 4 times larger.

The Thumper Remains HD pack has 1121 map textures that are larger than their stock copy in
a `*DML.zip`. The plugin accepts the size of all 1121.

## Known limits

- For HUD and GUI images, the plugin is for exact 2x, 4x or 8x copies of the stock images.
  The HD packs of two installs (Thumper Remains, the hrfix install) have no such 2D images:
  their 2D images are new designs at other sizes, made to show at their real size. The
  plugin does not change them.
- 16-bit images are not changed.
- Not tested: images of `Shell.zip` (menus), fonts, terrain and sky.
- The plugin finds an image by its name only, and the game keeps one bitmap for each name.
  `make_hr_lists.py` leaves out a name that has a different size in a different stock zip:
  `door` and `light`. HD copies of these two interior textures still show the wrong part.
  No stock map places an interior that uses them; `savana.dml` names both but no interior
  uses it, and the titan interiors that use `light` are on no stock map.
- Four interior textures share their name and stock size with a skin: `display5`,
  `metal_64b`, `pannel2`, `wall1`. They are in the list since 2026-12-09. The skins are on
  doors, elevators and pads, which have no damage marks, so DamageScale is not affected.
  On Raindance (`bunker4` uses `metal_64b`) the plugin changed `metal_64b` 512x256 to
  128x64. Not checked by eye: an elevator or pad with the HD `metal_64b` skin.

## Build

Visual Studio 2019 Build Tools, x86:

    MSBuild.exe HiResHud.vcxproj /p:Configuration=Release /p:Platform=Win32

`HiResHud.txt` comes from `hires/make_hr_lists.py`:

    python hires/make_hr_lists.py <stock Tribes folder> <output folder>
