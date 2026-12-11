# T1Fixes

Bug fixes for Starsiege: Tribes 1, as plugins.

- **Server plugins** are for the stock **1.11** dedicated server.
- **Client plugins** work on both the **1.40** and the **1.41** client. Both exes were tested in
  the game, and every client plugin loaded on each.
  ([Details](docs/FINDINGS.md#140-client-tribesexe-3031040-bytes))

The fix plugins check the game's code, not its version number, before they change anything. On a
`Tribes.exe` with different code they change nothing.

Prebuilt DLLs are on the [Releases](https://github.com/shadoh420/T1Fixes/releases) page.

## What goes where

| Plugin | Install on | What it fixes | Needs the other side? |
|---|---|---|---|
| `SkiFix.dll` | Server | Ski bug, flag non-reg, flag warp, flag stuck on a wall | No. It fixes these for every player, also players on a stock client. |
| `AimLag.dll` | Server | Shots fire along the aim from 64 ms earlier | No |
| `IdleWait.dll` | Server | High CPU use of a server with nothing to do, mostly under Wine | No |
| `ConsolePoll.dll` | Server | CPU cost of the console window under Wine | No |
| `SkiFix140` | Client | Movement prediction that matches a SkiFix server. Smaller flag warps. | Yes. It does something only on a SkiFix server. |
| `StarFix140` | Client | Black night sky | No, it works on any server |
| `LightFix140` | Client | Dark patches next to projectile lights | No, it works on any server |
| `ItemFix140` | Client | Crash while joining a server | No, it works on any server |
| `HiResHud`, `DamageScale` | Client | HD texture packs | No, it works on any server |
| `HudKit` | Client | Console functions for HUD scripts | No, it works on any server |

- **Server operators:** install `SkiFix.dll`. Players do not need anything for the fixes to
  work. The other server plugins are optional.
- **Players:** install `T1Fixes140.dll`. It has every client plugin in one file.

The bugs that SkiFix fixes:

- **Ski bug.** A fast player stops suddenly.
- **Flag non-reg.** At high speed, a player goes through the flag and does not get it.
- **Flag warp.** A dropped flag jumps to a different position on the client.
- **Flag stuck on a wall.** A flag dropped in the air against a wall can stay in the air. We
  found this in our tests. Players do not report it.

---

# Server (1.11)

## Install a server plugin

Every server plugin installs the same way:

1. Make sure a compatible `mem.dll` plugin loader is next to `Tribes.exe`.
2. Put `<Name>.dll` in the server's `plugins\` folder.
3. Add `$PluginLoader::<Name> = True;` to `plugins\scripts\PluginLoader.cs`.

A note on the loader: on stock 1.11 under Wine, the 5,120-byte LT `mem.dll` loaded SkiFix v9.
Its SHA-256 is `a9dbff25a0ae1bb2d1b5eb327a87c594cb85cdbb8376221340debca393f19b68`. The
140,800-byte `mem.dll` from our reference install did not load SkiFix, even with step 3 done.

AimLag and IdleWait read their settings once a second, so you can change them while the server
runs.

## SkiFix.dll

SkiFix fixes the four bugs above for every player. Clients with SkiFix140 also predict the
movement the way the server calculates it.

**Check:** when the first player moves, `console.log` shows
`SkiFix v10 active: players get 8 collision passes per tick`.

**See which clients have SkiFix140 (v10 or later):** a client with a SkiFix plugin adds one
line to `console.log` when it joins:

- `SkiFix: client 2049 has a SkiFix client: game 140, version 8` is SkiFix140 v8 or later. A
  1.50 client shows `game 150`.
- `SkiFix: client 2049 has a SkiFix client without a version (SkiFix140 v7 or older)` is an
  older SkiFix140.

A client without a plugin adds no line. To find the player's name, match the number to the
`CONNECT: 2049 ...` line. The server logs the version only as a number, so a client cannot
write other text to the log. Older clients and older servers ignore the new parts of the
handshake.

**What it changes:**

- Players, items, grenades and mines get 8 collision passes for each tick, not 3. Vehicles keep
  the stock 3.
- A player does not lose speed when the collision passes stop. The game's fallback step runs
  with the player at rest, as on stock, and then the player gets the speed back. Other objects
  do not change.
- A player touches flags, items and station triggers along all of each tick. This includes a
  tick in which the player bounces off something.
- When an item, grenade or mine bounces, the server sends its position and speed immediately.
  The update of a moving item each second also sends its speed. On a busy server, these updates
  go before most other updates.
- An item stops only on a surface that can hold it, and a wall does not hold an item. Grenades
  and mines keep the stock rule on purpose: a grenade that hits a player still stops there in
  the air, and a mine can still rest against a wall.

**Results** (private 1.11 server, DangerousCrossingLT, a 1.40 client connected unless the row
says "no client"):

| | Stock | SkiFix |
|---|---|---|
| Flag grabs at 70 / 100 / 130 m/s (of 16) | 16 / 13 / 9 | 16 / 16 / 16 |
| Ski paths with a sudden stop (of 18; chosen because they stopped on stock and not with SkiFix in a no-client run) | 16 | 1 |
| Ski paths with a sudden stop, no client (all 300 trials) | 30 | 13 |
| Largest flag snap, 160 ms ping, 2% loss (18 drops) | 16.3 m | 3.6 m server only, 4.0 m with SkiFix140 |
| Worst flag error, clean link (18 drops) | 16.9 m | 16.1 m server only, 5.2 m with SkiFix140 |
| Busy server: flag distance before the client sees the drop (median of 8 throws) | 9.3 m | 1.6 m |
| Flag dropped from the air against a wall stays in the air (of 44, no client) | 18 | 0 |

In the two flag rows, a moving player crossed each drop's path; those runs used SkiFix v5 and
SkiFix140 v2. Tests under Wine and with vehicles, version history and known limits are in
[docs/FINDINGS.md](docs/FINDINGS.md#10-skifix-history-and-more-tests).

## AimLag.dll

A stock 1.11 server fires a shot along the aim the player had two moves (64 ms) earlier. A
flick that ends on the fire key sends the round down the old aim, and a held chaingun lags the
same way. AimLag uses the fix of the 1.50 rebuild: it corrects the direction of the round. The
player's movement, and what other players see, do not change. Bots are left alone.

- Disc, blaster, plasma and laser get the full yaw and pitch correction.
- Chaingun, grenade launcher and mortar get the yaw correction. Their pitch comes from the
  player's animated arm, unless `$pref::aimFromView = 1;` is set.
- If the plugin cannot rebuild the player's aim exactly, the shot stays stock.

| Setting | Effect |
|---|---|
| `$pref::aimLagFix = 0;` | Stock aim. The fix is on if this is not set. |
| `$pref::aimFromView = 1;` | Chaingun, grenade launcher and mortar pitch with the view, as bots already do. This changes where those rounds go, so it is off by default. |
| `$pref::aimLagDiag = 1;` | Show each correction in the console: `[AIMLAG] client <id> fix corrected=<deg> (queued yaw=<deg> pitch=<deg>)`, and `burst` for a held weapon. |

Do not use it with `ForcePlayerSim.dll`, which delays every shot instead. If that plugin hooks
the game first, AimLag does not load. If it hooks the game later, AimLag leaves every shot stock.

Result: a disc fired as a 50-degree flick ends left 50 and 38 degrees behind the aim on stock,
and within 0.1 degree of it with AimLag.
[All tests](docs/FINDINGS.md#8-idlewait-consolepoll-and-aimlag-tests)

## IdleWait.dll

A dedicated 1.11 server ends each pass of its main loop with `Sleep(1)`, but the game moves
only in 32 ms ticks. Under Wine the loop runs about 300 times a second, and an empty server uses
about a fifth of a CPU core. IdleWait waits on the server's network sockets instead. The wait
ends at the next tick, at the next packet that is due to a client, or when a packet arrives.

While a client is connected, IdleWait also sends each packet when it is due, with a 1 ms clock.
Stock 1.11 uses `GetTickCount`, which moves in steps of about 16 ms.

| Setting | Effect |
|---|---|
| `$pref::serverIdleWait = 0;` | Always use the stock `Sleep(1)`. |
| `$pref::serverOccupiedWait = 0;` | Use the stock `Sleep(1)` and the stock send clock while a client is connected. |
| `$pref::serverWaitStats = 1;` | Every 10 s, show loops per second, time waited, and how late ticks and packets were. |

Both waits are on if these settings are not set.

Results: on a Wine 11 cloud VM, an empty server went from 21% to 5% of one vCPU. On Windows 10,
an empty server went from 64 loops a second to 31.
[All tests](docs/FINDINGS.md#8-idlewait-consolepoll-and-aimlag-tests)

Limits:

- Under a flood of packets the loop can run more often than on stock. Otherwise it never runs
  more often than on stock.
- The ping and resend timers of a connection (every 3,000 ms, `VCProtocol::checkTimeout`) can
  run up to one tick (32 ms) late.

## ConsolePoll.dll

The console window of a dedicated server checks for typed input on each pass of the main loop.
Under Wine each check is a round trip to `conhost.exe`, hundreds of times a second.

**If you never type in the console window, you do not need this plugin.** Add
`$WinConsoleEnabled = false;` to the server config instead. This saves more. The window then
shows nothing and takes no input, and `console.log` is written as before.

If you use the console window, ConsolePoll keeps it but checks for input at most every 100 ms.
Typed keys can show up to 100 ms late. Output does not change.
[Tests](docs/FINDINGS.md#8-idlewait-consolepoll-and-aimlag-tests)

---

# Client (1.40/1.41)

## Install

1. Install the `rasadhlp.dll` plugin loader next to the client's `Tribes.exe`. On Windows 8 or
   later, this loader also needs the `AutodialDLL` registry fix.
2. Remove any of these from the client's `plugins\` folder: `SkiFix140.dll`, `StarFix140.dll`,
   `ItemFix140.dll`, `LightFix140.dll`, `HiResHud.dll`, `DamageScale.dll`, `HudKit.dll`.
3. Put `T1Fixes140.dll` in `plugins\`.
4. For HD textures, also put `HiResHud.txt` and `DamageScale.txt` in `plugins\`
   ([HD textures](#hd-textures)).
5. Join servers by host name (`localhost` or a DNS name). If you connect to a bare IP address,
   no plugins load.

`T1Fixes140.dll` has SkiFix140, StarFix140, ItemFix140, LightFix140, HiResHud, DamageScale and
HudKit. Each part works the same as its separate DLL. Do not install it together with the
separate DLLs: the second copy of a plugin finds the code already changed. (Releases before
v1.13 do not have ItemFix140 or LightFix140 in it.)

The separate DLLs are still on the Releases page. Put any of them in `plugins\` the same way.

## How to check that each part loaded

| Plugin | Check |
|---|---|
| SkiFix140 | After the map loads, enter `echo($SkiFix::active);`. `1` means the server has SkiFix and the client predicts as it does. `0` means stock prediction. |
| StarFix140 | On the first night map: `StarFix140 loaded: stars drawn without the depth test` |
| LightFix140 | When the first light touches the terrain: `LightFix140 loaded: lit terrain squares keep their lightmap precision` |
| ItemFix140 | The loader writes "ItemFix140Plugin". The plugin itself writes nothing, because a console call from it can crash the game. |
| HiResHud | `HiResHud: on, <n> stock sizes` |

## SkiFix140

SkiFix140 does something only on a SkiFix server. On another server it stays off, and the
client predicts movement as stock 1.40 does.

- The client calculates player movement with the same rules as the server: 8 collision passes
  for each tick, no 1.40 escape pass, a player keeps speed when the passes stop, and the
  fallback step runs at rest. Vehicles keep the stock 1.40 passes.
- On the client, a flag, item, grenade or mine does not bounce off a player. The server
  calculates the bounce and sends it. (A player is never in exactly the same position on the
  client as on the server, so a bounce that the client calculates can go in the wrong
  direction.)
- As on the server, an item stops only on a surface that can hold it.

From SkiFix140 v8, `echo($SkiFix::serverVersion);` shows the server's SkiFix version: 10 or
later, or 0 for SkiFix v9 and older. The console also shows it when the server answers.

Update SkiFix and SkiFix140 together. See [Side effects](#side-effects-of-skifix-and-skifix140).

## StarFix140: stars at night

In 1.40 the night sky is black. The client draws the stars, but each one fails the depth test
behind the sky. StarFix140 draws the stars with the depth test off. Terrain, buildings and
players are drawn after the stars, so they still cover them. Tested on StarFallLT in first and
third person. [Details](docs/FINDINGS.md#9-starfix140-and-lightfix140)

As on stock 1.11, there are no stars below the camera's horizon. If the terrain in front of
you is lower than your eyes, the sky between the horizon and the hills stays black.

## LightFix140: dark patches next to projectile lights

On night maps, a blaster bolt, a disc or an explosion near the ground makes dark, flickering
blocks with square edges on the terrain next to its glow. 1.40 rounds the lightmap of each lit
terrain square down to 4 bits per channel. LightFix140 rounds to the nearest value and keeps 8
bits per channel.

Tested on Desert_Of_Death at night with the same camera before and after: the dark bands are
gone in all 100 frames. With `$pref::OpenGL::Use32BitTex = "True";` a lit square matches the
rest of the terrain. With the default 16-bit textures, a lit square is still about 3% darker on
average (up to 6%), with a faint green tint. On a day map (LuckySeven) the stock bands are
faint, and they are gone too. Terrain without a light does not change.
[Details](docs/FINDINGS.md#9-starfix140-and-lightfix140)

## ItemFix140: crash while joining

A script that calls `getItemCount` or `getItemType` while the client downloads a server's
datablocks (for example an item HUD that asks each second) can crash the game at
`Tribes.exe+0x899be`: the client already has the full item count, but some items are not there
yet. ItemFix140 skips an item that is not there yet. After the download, the
commands give the same results as stock.

ItemFix140 cannot stop a call from a start-up script, which runs before the plugin loader. That
crash is at `+0x8999c` (there is no datablock manager yet).

## HD textures

The plugins add no textures. They make the game show the HD textures you install at the stock
size, with all their pixels. This is all on the client, so it works on any server, also on a
stock one.

1. Install the pack as its own instructions say. Most packs replace the stock zips in `base\`
   (`Entities.zip`, `*DML.zip`, `*World.zip`). Keep a copy of the zips it replaces.
2. Put `T1Fixes140.dll` (or `HiResHud.dll` and `DamageScale.dll`) in `plugins\`.
3. Put `HiResHud.txt` and `DamageScale.txt` in `plugins\` too. **Without them nothing
   changes.** The lists give the stock size of each image, and the plugins change only images
   on the lists.

To check, open the console after joining. `HiResHud: on, <n> stock sizes` means the list
loaded, and each HD image the plugin changed has a line `HiResHud: <name> <size> shown as
<stock size>`. `HiResHud: no plugins\HiResHud.txt, HD images off` means step 3 is missing.

| Part of the pack | Zip | Needs |
|---|---|---|
| Interior textures | `*DML.zip` | HiResHud (2x, 4x, 8x... copies) |
| HUD and GUI images | `Interface.zip` | HiResHud (exact 2x, 4x... copies) |
| Shape skins | `Entities.zip` | Nothing to show them. DamageScale for the damage marks. |
| Terrain tiles | `*DML.zip` | Nothing |
| Skies | `*World.zip` | No plugin changes them. Not tested. |

- **HiResHud** gives the game the stock size of HUD, GUI and interior images and uploads all
  the pixels. Without it, a 4x HUD image shows 4 times larger, and a 4x interior texture shows
  only its top-left quarter. The HiResHud of the v1.7 release does only HUD and GUI images.
  Use v1.8 or later for interior textures. [Details](hires/HiResHud/README.md)
- **DamageScale** keeps damage marks on HD skins at the same relative size and place as on a
  stock skin. Keep shape skins (armor, vehicles, turrets, stations) off any hrfix list and off
  `HiResHud.txt`. [Details](hires/DamageScale/README.md)

You do not need the hrfix DLL or its lists. An image that is not a power of 2 times its stock
size (for example an 11x11 crosshair for a 9x9 one) is not changed and shows at its own size;
the console says so. Two interior textures (`door`, `light`) are not in the list; see
`hires/HiResHud/README.md`. `hires/make_hr_lists.py` makes `DamageScale.txt` and
`HiResHud.txt` from a stock install.

Terrain tiles: on Raindance, 4x copies of the 146 lush tiles showed all their pixels near and
far, also from 120 m above the ground, with and without HiResHud, and the two gave the same image. Not tested: the other terrain
types (desert, ice, mars, mud, and so on) and terrain detail settings below the maximum.

## HUD games and HudKit

The `hud` folder has two HUD games (HUDtris, SkiJet) and HudKit, a plugin that adds console
functions for HUD scripts. See [hud/README.md](hud/README.md).

---

# Side effects of SkiFix and SkiFix140

Version numbers below are T1Fixes releases (v1.5, v1.6), not the plugins' own numbers (SkiFix
v10, SkiFix140 v8). For example, release v1.6 has SkiFix v9 and SkiFix140 v6.

- A player can come out of a corner with a sudden increase in speed.
- A player touches a flag on more grazing passes than on stock (IceDaggerLT, no client, 1.2 m
  to the side at 30 to 50 m/s: 6 to 8 of 16 directions against 4 of 16).
- A dropped flag can make more small corrections (1 to 2 m) when it bounces.
- On a busy server, other updates can wait one packet longer when an item moves.
- With SkiFix140, a flag can go into a player for a short time before the server's bounce
  arrives, and a grenade can go 1 to 2 m into or past a player before the server's stop arrives.
- A client without SkiFix140 can show a short stop, or a flag warp, before the server corrects
  it.
- A stock server logs one "unknown command" line when a SkiFix140 client connects.
- With a SkiFix server older than v1.5, a SkiFix140 client shows a grenade fly on through a
  player until the server corrects it.
- Mixed versions predict vehicles differently. Servers older than v1.6 give vehicles 8 passes,
  and v1.6 servers give 3. Clients older than v1.6 predict 8. So a v1.6 client on an older
  server, or an older client on a v1.6 server, does not match the server.

Known limits: [docs/FINDINGS.md](docs/FINDINGS.md#7-known-limits).

# Build

You need Visual Studio with the C++ x86 tools.

- `server-1.11\build.cmd` builds the four server DLLs.
- `client-1.40\build.cmd` builds the client DLLs and `T1Fixes140.dll`.
- The separate HiResHud, DamageScale and HudKit DLLs build from their `.vcxproj` files
  (Release, Win32). Their lists are `hires/HiResHud/HiResHud.txt` and
  `hires/DamageScale/DamageScale.txt`.

# License

MIT, see [LICENSE](LICENSE). Exception: the original HUDtris 1.1 script and art in
`hud/config/Modules/HUDtris` stay Cowboy's. The MIT license applies only to the 1.40 port
changes in HUDtris.
