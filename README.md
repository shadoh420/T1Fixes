# T1Fixes

These plugins repair three Tribes 1 bugs:

- **Ski bug.** A fast player stops suddenly.
- **Flag non-reg.** Above approximately 75 m/s, a player goes through the flag and does not get it.
- **Flag warp.** A dropped flag jumps to a different position on the client.

The server plugin repairs the ski bug and the flag non-reg. For the flag warp, use the server plugin and the client plugin together.

Prebuilt DLLs are on the [Releases](https://github.com/shadoh420/T1Fixes/releases) page.

## Server: SkiFix.dll (1.11)

1. Put `SkiFix.dll` in the `plugins\` folder of the server.
2. Add `$PluginLoader::SkiFix = True;` to `plugins\scripts\PluginLoader.cs`.

The plugin operates only on the stock 1.11 `Tribes.exe`. On a different file, it does not change the game.

## Client: SkiFix140.dll (1.40)

1. Put `SkiFix140.dll` in the `plugins\` folder of the client.

The plugin is off on a stock server. It operates only when the server uses SkiFix.

## Build

Use `build.cmd` in each folder. You must have Visual Studio with the C++ x86 tools.

## Changes

Server:

- A player does not lose speed when the collision passes stop. Other objects do not change.
- All moving objects get 8 collision passes for each tick, not 3.
- A player touches flags, items and station triggers along all of each tick.
- When an item bounces, the server sends its position and speed immediately.
- The update of a moving item each second also sends its speed.

Client:

- The client calculates player movement with the same rules as the server.
- On the client, flags and items do not hit players. The server sends the true bounce.

## Results

Test: 1.40 client on a private 1.11 server, map DangerousCrossingLT.

| | Stock | SkiFix |
|---|---|---|
| Flag grabs at 70 / 100 / 130 m/s (of 16) | 16 / 13 / 9 | 16 / 16 / 16 |
| Ski paths with a sudden stop (of 18) | 16 | 1 |
| Largest flag warp, 160 ms ping, 2% loss (18 drops) | 16.3 m | 4.0 m |

## Side effects

- A player can come out of a corner with a sudden increase in speed.
- A dropped flag can make more small corrections (1 to 2 m) when it bounces.
- On the client, a flag can go into a player for a short time before the server bounce arrives.
- A client without SkiFix140 can show a short stop, or a flag warp, before the server corrects it.
- A stock server records one "unknown command" line when a SkiFix140 client connects.
- We did not test other maps, vehicles or player feel.

Details: [docs/FINDINGS.md](docs/FINDINGS.md).
