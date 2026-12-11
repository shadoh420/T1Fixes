# DamageScale

DamageScale is a Tribes 1.40/1.41 plugin. It makes damage marks the correct size on high
resolution shape skins (armor, vehicles, turrets, stations).

## The problem

The game makes a damaged skin from a copy of the skin. It stamps small damage bitmaps
(`dskin1_armor.png` and others, about 20x20 pixels) on the copy. These bitmaps are made
for the stock skin size. On a skin that is 4 times larger, each mark is 4 times smaller.

## What the plugin does

The plugin replaces the stamp function of `Tribes.exe` (`0x4d1580`). The new function
stamps each pixel of a damage bitmap as a block of N x N pixels:

    N = skin width / stock skin width

The stock widths are in `DamageScale.txt`. If a skin is not in that file, N is 1 and the
result is the same as stock. The places of the marks and the damaged area are the same as
stock.

## Install

1. Put `DamageScale.dll` and `DamageScale.txt` in the `plugins` folder.
2. Keep shape skins off the hrfix list (`$mj::hr` lines). Shapes do not need the stock
   size. A listed skin gives a damaged copy with the wrong width.

It works on both the 1.40 and the 1.41 exe (tested in the game on each). The plugin checks the
game's code, not its version number. On a `Tribes.exe` with different code it does nothing.

## Build

Visual Studio 2019 Build Tools, x86:

    MSBuild.exe DamageScale.vcxproj /p:Configuration=Release /p:Platform=Win32

`DamageScale.txt` comes from `hires/make_hr_lists.py` (the stock sizes of the PNG files in
the stock `Entities.zip`):

    python hires/make_hr_lists.py <stock Tribes folder> <output folder>
