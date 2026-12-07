# HiResHud

HiResHud is a Tribes 1.40/1.41 plugin. It shows high resolution HUD and GUI images at the
stock size on the screen, with all their pixels.

## The problem

The game draws a 2D image at the size of its bitmap. HUDs and GUI controls also use the
bitmap size to put the image on the screen. Thus an image with 4 times the pixels shows 4
times larger, and in the wrong position.

In 3D (interiors, skins, sky) the bitmap size has no effect. A 4x texture shows the same as
stock. 3D textures do not need a plugin or a list.

## What the plugin does

For each image in `HiResHud.txt` (the stock sizes of the images in the stock
`Interface.zip`):

1. When the game loads the image, the plugin writes the stock size in the bitmap. All the
   game code then uses the stock size.
2. When the game makes the OpenGL texture of the image, the plugin writes the real size
   for the duration of that step. The texture thus has all the pixels.

The plugin changes an image only if it is a power of 2 times larger than stock (2x, 4x,
8x). For a different size, it writes a console line and does not change the image.

The plugin loads nothing in advance and keeps nothing locked. It makes its code changes at
the first frame, on the game thread.

## Install

Put `HiResHud.dll` and `HiResHud.txt` in the `plugins` folder.

The plugin works only with the AfterHope 1.41 `Tribes.exe` (MD5 `941a5ddb...`). With a
different exe it writes "not the expected Tribes.exe; off" in the console and does nothing.

## Test result

Raindance, 4x copies of all 533 `Interface.zip` images: the HUD area is the same as stock,
pixel for pixel. The crosshair is at the stock size and position. With no plugin, the HUD
shows 4 times larger.

## Known limits

- The T1OpenGLMods overlay ("Show Custom Crosshair") does not replace a high resolution
  crosshair. The game crosshair shows.
- 16-bit images are not changed.
- Only the images of `Interface.zip` were tested. Images of `Shell.zip` (menus) and fonts
  were not tested.

## Build

Visual Studio 2019 Build Tools, x86:

    MSBuild.exe HiResHud.vcxproj /p:Configuration=Release /p:Platform=Win32

`HiResHud.txt` comes from `hires/make_hr_lists.py`:

    python hires/make_hr_lists.py <stock Tribes folder> <output folder>
