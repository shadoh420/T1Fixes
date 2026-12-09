# T1Fixes

These plugins repair three Tribes 1 bugs:

- **Ski bug.** A fast player stops suddenly.
- **Flag non-reg.** At high speed, a player goes through the flag and does not get it.
- **Flag warp.** A dropped flag jumps to a different position on the client.

The server plugin repairs all three. The client plugin makes the repair of the flag warp better.

The server plugin also repairs a rare problem that we found during tests. Players do not report it.
If a player drops the flag while in the air and against a wall, the flag can stay in the air.

Prebuilt DLLs are on the [Releases](https://github.com/shadoh420/T1Fixes/releases) page.

## Client, all in one: T1Fixes140.dll (1.40)

`T1Fixes140.dll` has all the 1.40 client plugins below: SkiFix140, StarFix140, ItemFix140,
LightFix140, HiResHud, DamageScale and HudKit. Use it in place of the separate DLLs, not with them: a
second copy of a plugin finds the code already changed. (ItemFix140 and LightFix140 are in
the DLL that `build.cmd` makes; the v1.7 release DLL does not have them.)

1. Remove `SkiFix140.dll`, `StarFix140.dll`, `ItemFix140.dll`, `LightFix140.dll`,
   `HiResHud.dll`, `DamageScale.dll` and `HudKit.dll` from the `plugins\` folder of the
   client, if they are there.
2. Put `T1Fixes140.dll` in the `plugins\` folder.
3. For high resolution textures, also put `HiResHud.txt` and `DamageScale.txt` there. Without
   them, HiResHud and DamageScale change nothing.

Each part works as its separate DLL does, with the same checks. `build.cmd` in
`client-1.40` builds it from the same sources.

## Server: SkiFix.dll (1.11)

1. Make sure the server has a compatible `mem.dll` plugin loader next to `Tribes.exe`.
2. Put `SkiFix.dll` in the `plugins\` folder of the server.
3. Add `$PluginLoader::SkiFix = True;` to `plugins\scripts\PluginLoader.cs`.

On stock 1.11 under Wine, the 5,120-byte LT `mem.dll` loaded SkiFix v9. Its SHA-256 is `a9dbff25a0ae1bb2d1b5eb327a87c594cb85cdbb8376221340debca393f19b68`. With the 140,800-byte `mem.dll` from our reference install, SkiFix stayed unloaded even with the setting above enabled.

The plugin operates only on the stock 1.11 `Tribes.exe`. On a different file, it does not change the game.

When the first player moves, `console.log` shows `SkiFix v10 active: players get 8 collision passes per tick`.

From v10, each client with a SkiFix plugin adds one line to `console.log` when it joins:

- `SkiFix: client 2049 has a SkiFix client: game 140, version 8` is SkiFix140 v8 or later. A 1.50 client shows `game 150`.
- `SkiFix: client 2049 has a SkiFix client without a version (SkiFix140 v7 or older)` is an older SkiFix140.

A client without a SkiFix plugin adds no line. Match the number to the `CONNECT: 2049 ...` line for the player's name. The server logs the version only as a number, so a client cannot write other text to the log. Older clients and older servers ignore the new parts of the handshake.

## Server CPU: IdleWait.dll (1.11)

A dedicated 1.11 server ends every pass of its main loop with `Sleep(1)`. The game advances only
in 32 ms ticks, so most passes do nothing. On Windows the loop runs about 64 times a second. Under
Wine, `Sleep(1)` returns after 1-3 ms, so the loop runs about 300 times a second and an empty
server uses about a fifth of a CPU core.

IdleWait replaces that `Sleep(1)` with a wait on the server's UDP sockets. The wait ends at the
first of these:

- the next 32 ms tick;
- the next packet that is due to a connected client;
- the arrival of a packet.

A wait for work is never shorter than the stock `Sleep(1)`; the plugin measures how long that takes
on the machine. An arriving packet ends a wait at once, and only every 8th early wake in a row also
takes the stock `Sleep(1)`. So under a flood of packets the loop can run more often than on stock
(under Wine, about 30 loops a second empty and up to about 380 at about 1,550 packets a second, with
ticks still on time). Otherwise it never runs more often than on stock.

While a client is connected, the server reads a 1 ms clock to decide when a packet is due. Stock
1.11 reads `GetTickCount`, which moves in steps of about 16 ms, so a packet can leave up to one
step late. With the 1 ms clock, each packet leaves when it is due.

1. Make sure the server has a compatible `mem.dll` plugin loader (see SkiFix above).
2. Put `IdleWait.dll` in the `plugins\` folder of the server.
3. Add `$PluginLoader::IdleWait = True;` to `plugins\scripts\PluginLoader.cs`.

Settings (read once a second, so you can change them while the server runs):

| Setting | Effect |
|---|---|
| `$pref::serverIdleWait = 0;` | Always use the stock `Sleep(1)`. |
| `$pref::serverOccupiedWait = 0;` | Use the stock `Sleep(1)` while a client is connected, and the stock send clock. |
| `$pref::serverWaitStats = 1;` | Every 10 s, show loops per second, time waited, and how late ticks and packets were. |

Both waits are on if the settings are not set. Before it changes anything, the plugin checks every
byte of the game that it uses. If one is different, it does not load.

Results on stock 1.11 with SkiFix and one other plugin. On the cloud VM, each test was stock, then
IdleWait, then stock again. In the stock runs, IdleWait was loaded with `$pref::serverIdleWait = 0;`. "Bots" are
scripted clients that move and fire. The packet gaps were recorded by one of the bots.

| Test | Stock | IdleWait |
|---|---|---|
| Wine 11, 2-vCPU cloud VM, empty: CPU (one vCPU) | 21.4%, 21.6% | 5.4% |
| Same VM, 2 bots: CPU | 22.1%, 24.0% | 7.5% |
| Same VM, 2 bots: context switches per second | 8,138, 8,184 | 2,312 |
| Same VM, 2 bots: average tick late | 6.4, 6.1 ms | 5.9 ms |
| Same VM, 2 bots: maximum packet late | 79, 72 ms | 178 ms (one 10 s window; the other four 39-80 ms) |
| Same VM, 2 bots: packets to a bot 150 ms or more apart (one minute) | 26, 25 | 14 |
| Same VM, 2 bots: longest gap between packets to a bot | 181, 170 ms | 201 ms |
| Same VM, two more plugins, 5 connected clients that only walk: CPU | 22.2%, 22.2% | 11.6% |
| Same, plus 2 bots: CPU | 29.6%, 28.0% | 20.6% |
| Same, plus 2 bots: average tick late | 7.3, 7.5 ms | 6.1 ms |
| Same, plus 2 bots: packets to a bot 150 ms or more apart (one minute) | 34, 33 | 20 |
| Same, plus 2 bots: longest gap between packets to a bot | 389, 201 ms | 370 ms |
| Windows 10, empty: loops per second | 64 | 31 |
| Windows 10, 4 bots: loops per second | 64 | 51 |
| Windows 10, 4 bots: average / maximum packet late | 9.6 / 41 ms | 9.1 / 13 ms |
| Windows 10, 12 bots: loops per second | 64 | 64 |

The median gap between packets to a bot was 100 ms in all runs. No console errors.

Known limit: the wait does not track a connection's ping and resend timers. These can run up to
one tick (32 ms) late. Their intervals are 3,000 ms (`VCProtocol::checkTimeout`).

## Server console: ConsolePoll.dll (1.11)

A dedicated server's console window checks for typed input on every pass of the main loop. Under
Wine each check is a round trip to `conhost.exe`, hundreds of times a second.

If you never type in the server's console window, you do not need this plugin. Add
`$WinConsoleEnabled = false;` to the server config instead. The window then shows nothing and takes
no input, and `console.log` is written as before. That setting also removes the cost of console
output, so it saves more than the plugin.

If you use the console window, ConsolePoll keeps it but checks for input at most every 100 ms.
Typed keys appear up to 100 ms later. Output is not changed.

1. Make sure the server has a compatible `mem.dll` plugin loader (see SkiFix above).
2. Put `ConsolePoll.dll` in the `plugins\` folder of the server.
3. Add `$PluginLoader::ConsolePoll = True;` to `plugins\scripts\PluginLoader.cs`.

Results on the same Wine 11 cloud VM as IdleWait, with 5 connected clients that only walk, then 2
bots more. CPU is the whole server, as a share of one vCPU. The console runs in every case except
the last column.

| Test | Console on | ConsolePoll | `$WinConsoleEnabled = false;` |
|---|---|---|---|
| With IdleWait: 5 clients | 10.3%, 10.3% | 8.7% | 8.4% |
| With IdleWait: 7 clients | 22.0%, 18.7% | 17.1% | 12.1% |
| Stock loop: 5 clients | 26.4% | 16.6% | |
| Stock loop: 7 clients | 36.1% | 25.2% | |

## Server aim: AimLag.dll (1.11)

A stock 1.11 server fires a player's shot along the aim the player had two moves (64 ms) earlier.
It handles the fire key of a move before it applies the turn of that move and of the one before.
A flick that ends on the fire key sends the round down the old aim. A held chaingun lags the same
way. Bots are left alone.

AimLag uses the fix of the 1.50 rebuild. When a player fires, and while the fire key is held, the
server turns the player's aim by the two waiting moves, lets the weapon fire, and then puts every
value back. Movement and what other players see do not change; only the direction of the round
does. Only the server needs the plugin.

- Disc, blaster, plasma and laser aim along the view, so they get the full yaw and pitch correction.
- Chaingun, grenade launcher and mortar get the yaw correction. Their pitch comes from the player's
  animated arm. With `$pref::aimFromView = 1;` it comes from the view instead, as it already does
  for bots. This changes where those rounds go, so it is off by default.
- Before each correction the plugin rebuilds the player's matrix from the current turn. If that
  does not match the matrix the player has, the shot stays stock.

1. Make sure the server has a compatible `mem.dll` plugin loader (see SkiFix above).
2. Put `AimLag.dll` in the `plugins\` folder of the server.
3. Add `$PluginLoader::AimLag = True;` to `plugins\scripts\PluginLoader.cs`.

Settings (read once a second, so you can change them while the server runs):

| Setting | Effect |
|---|---|
| `$pref::aimLagFix = 0;` | Stock aim. |
| `$pref::aimFromView = 1;` | Chaingun, grenade launcher and mortar pitch with the view. |
| `$pref::aimLagDiag = 1;` | Show each correction in the console: `[AIMLAG] client <id> fix corrected=<deg> (queued yaw=<deg> pitch=<deg>)`, and `burst` for a held weapon. |

The fix is on if `$pref::aimLagFix` is not set. Do not use it with `ForcePlayerSim.dll`, which
delays every shot instead: if that plugin has already hooked the game, AimLag does not load; if it
hooks the game later, AimLag leaves every shot stock. Before it changes anything, the plugin checks every byte of the
game that it uses. If one is different, it does not load.

Results on a loopback stock 1.11 server with SkiFix, and a scripted client that flicks 50 degrees
and fires, pitches 20 degrees and fires, and holds the chaingun while it turns. The client printed
its own aim as it pressed fire; the server logged the yaw and pitch each disc round left along.

| Disc round | Stock | AimLag |
|---|---|---|
| Fire as the 50-degree flick ends (2 rounds) | 50 and 38 degrees behind the client's aim | Within 0.1 degree of the client's aim |
| Fire 64 or 128 ms after the flick (4 rounds) | On the client's aim | On the client's aim |
| Fire as a 20-degree pitch flick ends | 15 degrees below the client's aim | Within 0.1 degree |

| Other checks | Result |
|---|---|
| Round direction against the corrected yaw | The same (the matrix turns with the yaw) |
| Chaingun held while turning at about 1 rad/s | Each move corrected by the two waiting moves (up to 4.6 degrees) |
| Shots left stock by the matrix check (on foot) | 0 |
| Chaingun at a steady pitch, `$pref::aimFromView` 0 and 1 | Same pitch (the arm follows the view when the pitch does not change) |

## Client: SkiFix140.dll (1.40)

1. Make sure the `rasadhlp.dll` plugin loader is installed next to the client's `Tribes.exe`. On Windows 8 or later, this loader also needs the `AutodialDLL` registry fix.
2. Put `SkiFix140.dll` in the `plugins\` folder of the client.

After joining a server, let the map load and enter `echo($SkiFix::active);` in the 1.40 client console. With `SkiFix140.dll` loaded, `1` means the server enabled matching movement prediction. `0` means the client is still using stock prediction, as it does on a server without SkiFix.

From SkiFix140 v8, `echo($SkiFix::serverVersion);` shows the server's SkiFix version: 10 or later, or 0 for SkiFix v9 and older. The same line in the console shows it when the server answers.

## Night sky stars: StarFix140.dll (1.40)

In 1.40 the night sky is black: the client draws the stars but nobody sees them. 1.40
draws every star at depth 1.0, and the sky behind the stars already holds a smaller depth
(about 0.9994-0.9997 in third person, 0.9988-0.9995 in first person), so every star fails
the depth test. StarFix140 draws the stars with the depth test off. The terrain, buildings
and players are drawn after the stars, so they still cover them.

1. Put `StarFix140.dll` in the `plugins\` folder of the client (the same loader as SkiFix140).
2. On the first night map, the console shows
   `StarFix140 loaded: stars drawn without the depth test`.

Tested on StarFallLT in first and third person: stars over the whole sky, and none over the
terrain, buildings, the player, the weapon or the HUD.

As on stock 1.11, there are no stars below the camera's horizon. If the terrain in front of
you is lower than your eyes, the sky between the horizon and the hills stays black.

The plugin works only with the AfterHope 1.41 `Tribes.exe` (MD5 `941a5ddb...`). With a
different exe it does nothing.

## Dark patches next to projectile lights: LightFix140.dll (1.40)

On night maps, a blaster bolt, a disc or an explosion near the ground makes dark bands and
blocks on the terrain next to its glow. They have square edges, and they flicker as the
projectile moves. For each terrain square a light touches, 1.40 builds a new lightmap from
the map's lightmap, and it rounds down twice on the way, to 4 bits per channel. At night one
step of 4 bits is a quarter or more of the light. LightFix140 rounds to the nearest value and
uploads that square's lightmap with 8 bits per channel.

1. Put `LightFix140.dll` in the `plugins\` folder of the client.
2. When the first light touches the terrain, the console shows
   `LightFix140 loaded: lit terrain squares keep their lightmap precision`.

Tested on Desert_Of_Death at night with blaster, disc and chaingun shots, with the same camera
before and after: the dark bands are gone in all 100 frames. With
`$pref::OpenGL::Use32BitTex = "True";` a lit square matches the rest of the terrain. With the
default 16-bit textures, the game stores the lightmap with 5 bits, so a lit square is still
about 3% darker on average (up to 6%), with a faint green tint. Terrain without a light does not change. On a
day map (LuckySeven) the stock bands are faint, and they are gone too.

The plugin works only with the AfterHope 1.41 `Tribes.exe` (MD5 `941a5ddb...`). With a
different exe it does nothing.

## Item crash on connect: ItemFix140.dll (1.40)

The script commands `getItemCount` and `getItemType` can crash the client. While the client
gets the datablocks of a server, it already has the full item count, but some items are not
there yet. A script that asks for an item at that time (for example an item HUD that asks
each second) crashes the game at `Tribes.exe+0x899be`. ItemFix140 skips an item that is not
there yet. After the download, the commands give the same results as stock.

A call in a script that runs at start-up, before the plugin loader, crashes at `+0x8999c`
(there is no datablock manager yet). A plugin cannot stop this crash, because it loads later.

Put `ItemFix140.dll` in the `plugins\` folder of the client. It is for the AfterHope 1.41
`Tribes.exe` only; with a different exe it does nothing. The plugin loader writes
"ItemFix140Plugin" in the console when it loads the DLL. ItemFix140 itself writes nothing in
the console: the loader runs it at the same time as the game, and a console call from it can
crash the game.

## HUD games and HudKit (1.40)

The `hud` folder has two HUD games (HUDtris, SkiJet) and HudKit, a plugin that adds console
functions for HUD scripts. See `hud/README.md`.

## High resolution textures (1.41)

In 1.40/1.41, three things need a plugin:

- HUD and GUI images (HiResHud).
- Interior textures (HiResHud).
- Damage marks on skins (DamageScale).

Shape skins show correctly with no plugin. The hrfix DLL and its lists are not necessary.

Terrain tiles (in the `*DML.zip` files) also need no plugin. In our tests on Raindance,
4x copies of the 146 lush tiles showed all their pixels near and far, also from 120 m above
the ground, with and without HiResHud. The two gave the same image. Not tested: the other
terrain types (desert, ice, mars, mud, and so on) and terrain detail settings below the
maximum.

### Using an HD texture pack

The plugins add no textures. They make the game show the HD textures you install at the
stock size, with all their pixels. Everything happens in your own `Tribes.exe` as images
load, so there is no server to set up and no extra step: it works on any server, also on a
stock one.

1. Install the pack as its own instructions say. Most packs replace the stock zips in
   `base\` (`Entities.zip`, `*DML.zip`, `*World.zip`). Keep a copy of the zips it replaces.
2. Put `T1Fixes140.dll` (or `HiResHud.dll` and `DamageScale.dll`) in `plugins\`.
3. Put `HiResHud.txt` and `DamageScale.txt` in `plugins\` too. **Without them nothing
   changes**: the lists give the stock size of each image, and the plugins change only
   listed images.
4. Join a server by host name (`localhost`, a DNS name). Connecting to a bare IP address
   loads no plugins.

To check, open the console after joining. `HiResHud: on, <n> stock sizes` means the list
loaded, and each HD image the plugin changed has a line `HiResHud: <name> <size> shown as
<stock size>`. `HiResHud: no plugins\HiResHud.txt, HD images off` means step 3 is missing.

What each part of a pack needs:

| Part of the pack | Zip | Needs |
|---|---|---|
| Interior textures | `*DML.zip` | HiResHud (2x, 4x, 8x... copies) |
| HUD and GUI images | `Interface.zip` | HiResHud (exact 2x, 4x... copies) |
| Shape skins | `Entities.zip` | Nothing to show them; DamageScale for the damage marks |
| Terrain tiles | `*DML.zip` | Nothing |
| Skies | `*World.zip` | No plugin changes them. Not tested |

An image that is not a power of 2 times its stock size (for example an 11x11 crosshair for a
9x9 one) is not changed and shows at its own size; the console says so. Two interior textures
(`door`, `light`) are not in the list; see `hires/HiResHud/README.md`.

### HUD, GUI and interior images: HiResHud.dll

The game draws a 2D image at the size of its bitmap, thus a 4x HUD image shows 4 times
larger. Interiors divide the texture coordinates by the bitmap size, thus a 4x interior
texture shows only its top left quarter, 4 times larger. HiResHud gives the game the stock
size and uploads all the pixels. See `hires/HiResHud/README.md`.

1. Get `HiResHud.dll` and `HiResHud.txt` from the Releases page, or build
   `hires/HiResHud/HiResHud.vcxproj` (Release, Win32) and use `hires/HiResHud/HiResHud.txt`.
2. Put both in the `plugins` folder.

The HiResHud of the v1.7 release does only HUD and GUI images. Use v1.8 or later for
interior textures.

### Damage marks on skins: DamageScale.dll

The game stamps small damage bitmaps on a copy of a skin. They are made for the stock skin
size, thus on a skin that is 2 or 4 times larger the marks are 2 or 4 times smaller.
DamageScale makes them the same relative size and puts them at the same places as on a
stock skin. See `hires/DamageScale/README.md`.

1. Get `DamageScale.dll` and `DamageScale.txt` from the Releases page, or build
   `hires/DamageScale/DamageScale.vcxproj` (Release, Win32) and use
   `hires/DamageScale/DamageScale.txt`.
2. Put both in the `plugins` folder.
3. Keep shape skins (armor, vehicles, turrets, stations) off any hrfix list and off
   `HiResHud.txt`.

Both plugins are for the AfterHope 1.41 `Tribes.exe` only. With a different exe they do
nothing. `hires/make_hr_lists.py` makes `DamageScale.txt` and `HiResHud.txt` from a stock
install.

## Build

Use `build.cmd` in `client-1.40` and `server-1.11`, and the `.vcxproj` files (Release, Win32)
for the separate HiResHud, DamageScale and HudKit DLLs. You must have Visual Studio with the
C++ x86 tools.

## Changes

Server:

- A player does not lose speed when the collision passes stop. Other objects do not change.
- After such a tick, the game's fallback step runs with the player at rest, as on stock, and then the player gets the speed back. (In v1.3 and earlier, the fallback could move a fast player without a collision test. In our tests it moved the player forward up to 1.3 m; a jump backward through a wall was also possible.)
- Players, items, grenades and mines get 8 collision passes for each tick, not 3. From v1.6, vehicles keep the stock 3.
- A player touches flags, items and station triggers along all of each tick. From v1.6 this also covers a tick in which the player bounces off something and changes direction or speeds up.
- When an item bounces, the server sends its position and speed immediately. From v1.5 this also covers grenades and mines. (Before, a client with SkiFix140 showed a grenade fly on through a player while the server's grenade stopped there. In our test the client's grenade got up to 3.0 m past the player before it was corrected; with v1.5, up to 1.8 m.)
- The update of a moving item each second also sends its speed.
- On a busy server, the updates of a moving item go before most other updates. (Before, the updates of a flag behind the player had to wait.) From v1.6 this also covers grenades and mines: in our test the client first showed a grenade thrown behind it 0.9 m into its flight, not 6.5 m.
- An item stops only on a surface that can hold it. A wall does not hold an item. Grenades and mines keep the stock rule on purpose: a grenade that hits a player still stops there in the air, and a mine can still rest against a wall.
- v1.5: if one of its writes fails, the plugin undoes the earlier ones before it declines to load.

Client:

- The client calculates player movement with the same rules as the server: 8 collision passes for each tick, no 1.40 escape pass, a player keeps speed when the passes stop, and the fallback step runs at rest. (v1.2 and earlier used 9 passes and the escape pass.)
- On the client, a flag, item, grenade or mine does not bounce off a player. The server calculates the bounce and sends it to the client immediately. (A player is never in exactly the same position on the client as on the server. Thus a bounce that the client calculates can go in the wrong direction.)
- v1.5: the plugin checks every address it reads and writes before it changes anything, and undoes its changes if a write fails. On a different `Tribes.exe` it does nothing.
- v1.6: the change above also covers copies the client received before the server answered (before, only copies created afterwards lost player collision).
- v1.6: as on the server, an item on the client stops only on a surface that can hold it.
- v1.6: vehicles keep the stock 1.40 collision passes, as they keep the stock 3 on the server.

## Results

Tests on a private 1.11 server, map DangerousCrossingLT. A 1.40 client was connected unless the row says "no client".

| | Stock | SkiFix |
|---|---|---|
| Flag grabs at 70 / 100 / 130 m/s (of 16) | 16 / 13 / 9 | 16 / 16 / 16 |
| Ski paths with a sudden stop (of 18; chosen because they stopped on stock and not with SkiFix in a no-client run) | 16 | 1 |
| Ski paths with a sudden stop, no client (all 300 trials) | 30 | 13 |
| Largest flag snap, 160 ms ping, 2% loss (18 drops) | 16.3 m | 3.6 m server only, 4.0 m with SkiFix140 |
| Worst flag error, clean link (18 drops) | 16.9 m | 16.1 m server only, 5.2 m with SkiFix140 |
| Busy server: flag distance before the client sees the drop (median of 8 throws) | 9.3 m | 1.6 m |
| Rare problem: flag dropped from the air against a wall stays in the air (of 44, no client) | 18 | 0 |

A moving player crossed each drop's path in the two flag rows. Those runs used SkiFix v5 and SkiFix140 v2.

On **stock DangerousCrossing under Wine**, we tested v1.6 with 16 passes at each of 70, 100 and 130 m/s. The server registered **38 of 48 flag touches** with SkiFix off and **48 of 48** with it on. On 18 ski paths selected for the sudden-stop bug, **16** had a sudden stop with SkiFix off and **0** with it on.

Vehicle tests covered the Scout. We ran 300 unpiloted Scout trials and checked client prediction with a 1.40 client piloting a Scout on 30 paths. These trials did not rate player feel. [Scout test details](docs/FINDINGS.md#7-known-limits)

## Side effects

- A player can come out of a corner with a sudden increase in speed.
- A dropped flag can make more small corrections (1 to 2 m) when it bounces.
- On a busy server, other updates can wait one packet longer when an item moves.
- On the client, a flag can go into a player for a short time before the server bounce arrives.
- A client without SkiFix140 can show a short stop, or a flag warp, before the server corrects it.
- A stock server records one "unknown command" line when a SkiFix140 client connects.
- With a SkiFix server older than v1.5, a SkiFix140 client shows a grenade fly on through a player until the server corrects it.
- Update both plugins together. Vehicles get 8 passes on servers older than v1.6 and 3 from v1.6, and clients older than v1.6 predict 8, so a v1.6 client on an older server, or an older client on a v1.6 server, predicts vehicles differently from the server.
- On the client, a grenade can go 1 to 2 m into or past a player before the server's stop arrives.
- A player touches a flag on more grazing passes than on stock (IceDaggerLT, no client, 1.2 m to the side at 30 to 50 m/s: 6 to 8 of 16 directions against 4 of 16).
- Known limits are listed in [docs/FINDINGS.md](docs/FINDINGS.md#7-known-limits).

Details: [docs/FINDINGS.md](docs/FINDINGS.md).

## License

MIT, see [LICENSE](LICENSE). Exception: the original HUDtris 1.1 script and art in
`hud/config/Modules/HUDtris` stay Cowboy's. The MIT license applies only to the 1.40 port
changes in HUDtris.
