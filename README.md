# T1Fixes

Fixes for two long-standing Tribes 1 bugs, for real servers (1.11) and clients (1.40):

- **The ski bug.** A fast skier sometimes stops dead for no visible reason.
- **Flag non-reg at speed.** Above roughly 75 m/s a player can pass straight through the flag
  without grabbing it.

Both bugs are decided by the server, so the server plugin is the actual fix. The client plugin only
makes a 1.40 client's prediction agree with a fixed server, so you don't see a brief stop before the
server's correction arrives.

| Folder | What | Runs on |
|---|---|---|
| `server-1.11/` | `SkiFix.dll` | 1.11 dedicated server, through the mem.dll PluginLoader |
| `client-1.40/` | `SkiFix140.dll` | 1.40 retail client, through rasadhlp's autoPluginLoader |
| `docs/FINDINGS.md` | causes, addresses, test results, advice for source ports | |

Prebuilt DLLs are on the [Releases](https://github.com/shadoh420/T1Fixes/releases) page; skip the
build steps below if you use those.

## Server: SkiFix (1.11)

What it does (players only, unless noted):

1. **No dead stop.** When `SimMovement` runs out of collision passes in a tick, it keeps the last
   clear position but no longer zeroes the player's velocity. Items, flags, vehicles and debris keep
   the stock behaviour. Both copies of that code are patched (`stepPosition` and `setPosition`).
2. **8 collision passes per tick instead of 3**, for every moving object (TribesXT's 1.40
   `skiBugFix` does the same on the client). Most pockets then resolve inside the tick.
3. **Triggers along the whole tick.** Stock T1 only looks for objects near the end of each 32 ms
   move, so at speed the flag can sit in the gap. The plugin adds the trigger objects (flags,
   dropped items, station triggers) found from the tick's start. Solid collision is unchanged.
4. **Tells SkiFix140 clients to match.** It defines `remoteSkiFixHello`, which answers a client's
   hello with `remoteSkiFix(1)`.

Install:

1. Build with `server-1.11\build.cmd`, which needs Visual Studio with the C++ x86 tools.
2. Copy `SkiFix.dll` into the server's `plugins\` folder.
3. Add `$PluginLoader::SkiFix = True;` to `plugins\scripts\PluginLoader.cs`.

It checks every byte it relies on first. On anything other than the stock 1.11 `Tribes.exe` it
changes nothing and declines to load.

## Client: SkiFix140 (1.40)

It matches the server's rules 1 and 2 in the client's own prediction. It is **off by default** and
resets on every connect. It only switches on when the server answers its hello, so on a stock server
the client behaves exactly like stock 1.40. It only patches the 1.40 retail `Tribes.exe`.

Install:

1. Build with `client-1.40\build.cmd`.
2. Copy `SkiFix140.dll` into the client's `plugins\` folder. This needs the usual
   rasadhlp.dll autoPluginLoader, and on Windows 8 or later the usual AutodialDLL registry fix.

On a SkiFix server the console shows `SkiFix140: server runs SkiFix, prediction matched: 1`.
`$SkiFix::active`, `$SkiFix::keptStops` and `$SkiFix::zeroedStops` report its state.

## Results

These come from private loopback servers on DangerousCrossingLT, with a light armour flung
through team 0's flag on its stand at 16 tick phases per speed, and along 18 ski paths that stop
on stock servers. With a real 1.40 client connected:

| | stock 1.11 | SkiFix |
|---|---|---|
| flag grabs at 70 / 100 / 130 m/s (of 16 each) | 16 / 13 / 9 | 16 / 16 / 16 |
| ski paths ending in a dead stop (of 18) | 16 | 1 |

With SkiFix140 on that client, it predicted 11 tick exhaustions with velocity kept and none as dead
stops. Without a client, over 300 random ski trials, dead stops went from 30 to 12. See
`docs/FINDINGS.md` for the full numbers.

## Side effects

- **Movement:** players come out of pockets with their speed instead of stopping. In the 300-trial
  run that showed up as more one-tick speed jumps (20 vs 8 stock) and slightly more stop-start
  (4 vs 2). There were no position pops.
- **Collision passes:** 8 passes apply to all moving objects. The extra work only happens when a
  tick needs it. Vehicles were not tested.
- **Flag grabs:** fast caps now always grab. Regulars will notice.
- **Clients without SkiFix140** on a SkiFix server can still briefly predict a stop and get
  corrected: a small hitch instead of a dead stop.
- **Stock servers** may log an unknown-command line when a SkiFix140 client says hello.
- **Not tested yet:** other maps, real latency and packet loss, vehicles, and hands-on feel.
