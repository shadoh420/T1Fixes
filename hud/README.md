# T1HudStuff

HUD games and a HUD plugin for Tribes 1.40.

| Item | What it is | Needs the plugin |
|---|---|---|
| `config/Modules/HUDtris` | Cowboy's HUDtris 1.1 (1999), ported to 1.40. A falling-block game in a HUD. | No |
| `config/Modules/SkiJet` | SkiJet. An original endless runner in a HUD. | No |
| `plugin/HudKit` | HudKit. A plugin that adds console functions for HUD scripts. | (is the plugin) |
| `plugin/DamageScale` | DamageScale. A plugin that makes damage marks the correct size on high resolution skins. | (is a plugin) |
| `tools/make_hr_lists.py` | Makes `DamageScale.txt` and hrfix texture lists. | No |

## Install the HUD games

1. Close Tribes.
2. Copy the `config` folder of this repo into your Tribes folder. Let it merge with your `config` folder.
3. Start Tribes and join a game.

The games load from `config\Modules`. You do not need to change other files.

### HUDtris keys

| Key | Action |
|---|---|
| `alt t` | Show or hide HUDtris |
| `left`, `right` | Move the block |
| `down` | Drop the block faster |
| `up` | Turn the block |

### SkiJet keys

| Key | Action |
|---|---|
| `alt j` | Show or hide SkiJet |
| `space` | Start the run. Push to hop. Hold to fly with the jet. |

Jet over mines and turrets. Discs fly at different heights: go under them or over them.
The jet uses energy. Energy fills again when you are on the ground.

Note: when a game shows, it uses its keys. For example, `space` does not ski while SkiJet shows.
Hide the game to use the keys in Tribes again.

You can move a game on the screen: drag it, the same as a stock HUD. Tribes keeps the position.

## Install HudKit

1. Get `HudKit.dll` from the Releases page, or build it (see below).
2. Close Tribes.
3. Put `HudKit.dll` in the `plugins` folder of your Tribes folder.

HudKit is for Tribes 1.40 only. It uses fixed addresses in the 1.40 exe.

## HudKit functions

| Function | Returns |
|---|---|
| `HudKit::getVersion()` | The HudKit version, for example `0.1`. |
| `Image::getSize(file)` | `"width height"` of a `.png` or `.bmp` file, for example `"224 96"`. Returns `""` if the file is not found. |
| `Time::getMs()` | The milliseconds since HudKit started. |
| `Time::elapsed(tag)` | The seconds since the last call with the same tag. The first call returns `0`. |

`Image::getSize` finds files the same way as the `<B>` tag in HUD text. It looks in `config`,
then in mod folders, then in `base`. It finds loose files and files in zips.

Use `Time::elapsed` for a game loop. Do not use `schedule()` delays as a clock: `schedule()`
counts game time, and game time can go faster than real time.

`Time::getMs` uses whole milliseconds. Script numbers are 32-bit floats, so after approximately
4.6 hours the value is not precise to 1 ms.

To find if HudKit is loaded, use this in a script:

```
if (isFunction("HudKit::getVersion"))
	echo("HudKit " @ HudKit::getVersion());
```

## Build HudKit

You need Visual Studio 2019 with the C++ desktop tools (toolset v142).

1. Open `plugin/HudKit/HudKit.vcxproj`.
2. Select `Release` and `Win32`.
3. Build. The DLL is `plugin/HudKit/Release/HudKit.dll`.

From a command line:

```
MSBuild plugin\HudKit\HudKit.vcxproj -p:Configuration=Release -p:Platform=Win32
```

## DamageScale

The game stamps small damage bitmaps on a copy of a skin. They are made for the stock skin
size, thus on a skin that is 2 or 4 times larger the marks are 2 or 4 times smaller.
DamageScale makes them the same relative size and puts them at the same places as on a
stock skin. See `plugin/DamageScale/README.md`.

1. Build it (as HudKit, with `plugin/DamageScale/DamageScale.vcxproj`).
2. Put `DamageScale.dll` and `plugin/DamageScale/DamageScale.txt` in the `plugins` folder.
3. Keep shape skins (armor, vehicles, turrets, stations) off any hrfix list.

DamageScale is for the AfterHope 1.41 `Tribes.exe` only. With a different exe it does
nothing.

## Tests

The `tests` folder has the scripts that tested these items in the game.

1. Make a copy of your Tribes folder. The game changes config files when it stops.
2. Put the `.cs` files from `tests` in the `config` folder of the copy.
3. Run `tests\run_hudtest.ps1 -Root <copy folder> -Script <test>.cs`.
4. Read the `HUDTEST` lines in `console.log` of the copy.

`hudtris_orig_test.cs` also needs Cowboy's original `cowboy\HUDtris.cs`, which is not in this repo.

## Draw the SkiJet art again

`tools/skijet_art.py` draws all the SkiJet images. It needs Python 3 and Pillow.

```
python tools/skijet_art.py config/Modules/SkiJet
```

## Things to know for HUD scripts in 1.40

- A `FearGuiFormattedText` control always has the width of its parent. If a bitmap is wider
  than that width, the control does not show the bitmap, and it gives no error.
- Do not mix two fonts on one line of right-aligned text. The two parts show on top of each other.
- `newActionMap` on a map that exists clears that map. Make your own map, and use
  `pushActionMap` and `popActionMap`.

## License

MIT, see `LICENSE`. Exception: the original HUDtris script and art stay Cowboy's. The MIT
license applies only to the 1.40 port changes in HUDtris.

## Credits

- HUDtris 1.1: (c) 1999 Cowboy. Cowboy asks only for credit. His readme is in
  `config/Modules/HUDtris/readme_HUDtris.txt`. The 1.40 port changes are marked `1.40 PORT`
  in the script.
- HudKit starts from the BovExpansion 1.40 plugin template.
