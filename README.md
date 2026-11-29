# T1Fixes

These plugins repair two Tribes 1 bugs:

- **Ski bug.** A fast player stops suddenly.
- **Flag non-reg.** Above approximately 75 m/s, a player goes through the flag and does not get it.

The server plugin repairs the bugs. The client plugin is optional. It makes the client movement agree with the server.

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

- A player does not lose speed when the collision passes stop. Other objects do not change.
- All moving objects get 8 collision passes for each tick, not 3.
- A player touches flags, items and station triggers along all of each tick.

## Results

Test: 1.40 client on a private 1.11 server, map DangerousCrossingLT.

| | Stock | SkiFix |
|---|---|---|
| Flag grabs at 70 / 100 / 130 m/s (of 16) | 16 / 13 / 9 | 16 / 16 / 16 |
| Ski paths with a sudden stop (of 18) | 16 | 1 |

## Side effects

- A player can come out of a corner with a sudden increase in speed.
- Fast flag caps always get the flag.
- A client without SkiFix140 can show a short stop before the server corrects it.
- A stock server records one "unknown command" line when a SkiFix140 client connects.
- We did not test other maps, network lag, vehicles or player feel.

Details: [docs/FINDINGS.md](docs/FINDINGS.md).
