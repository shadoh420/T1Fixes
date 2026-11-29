# T1Fixes

These plugins repair three Tribes 1 bugs:

- **Ski bug.** A fast player stops suddenly.
- **Flag non-reg.** At high speed, a player goes through the flag and does not get it.
- **Flag warp.** A dropped flag jumps to a different position on the client.

The server plugin repairs all three. The client plugin makes the repair of the flag warp better.

The server plugin also repairs a rare problem that we found during tests. Players do not report it.
If a player drops the flag while in the air and against a wall, the flag can stay in the air.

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
- After such a tick, the game's fallback step runs with the player at rest, as on stock, and then the player gets the speed back. (In v1.3 and earlier, the fallback could move a fast player without a collision test. In our tests it moved the player forward up to 1.3 m; a jump backward through a wall was also possible.)
- All moving objects get 8 collision passes for each tick, not 3.
- A player touches flags, items and station triggers along all of each tick.
- When an item bounces, the server sends its position and speed immediately.
- The update of a moving item each second also sends its speed.
- On a busy server, the updates of a moving item go before most other updates. (Before, the updates of a flag behind the player had to wait.)
- An item stops only on a surface that can hold it. A wall does not hold an item.

Client:

- The client calculates player movement with the same rules as the server: 8 collision passes for each tick, no 1.40 escape pass, a player keeps speed when the passes stop, and the fallback step runs at rest. (v1.2 and earlier used 9 passes and the escape pass.)
- On the client, a flag does not bounce off a player. The server calculates the bounce and sends it to the client immediately. (A player is never in exactly the same position on the client as on the server. Thus a bounce that the client calculates can go in the wrong direction.)

## Results

Test: 1.40 client on a private 1.11 server, map DangerousCrossingLT.

| | Stock | SkiFix |
|---|---|---|
| Flag grabs at 70 / 100 / 130 m/s (of 16) | 16 / 13 / 9 | 16 / 16 / 16 |
| Ski paths with a sudden stop (of 18) | 16 | 1 |
| Largest flag warp, 160 ms ping, 2% loss (18 drops) | 16.3 m | 4.0 m |
| Busy server: flag distance before the client sees the drop (median of 8 throws) | 9.3 m | 1.6 m |
| Rare problem: flag dropped from the air against a wall stays in the air (of 44) | 11 | 0 |

## Side effects

- A player can come out of a corner with a sudden increase in speed.
- A dropped flag can make more small corrections (1 to 2 m) when it bounces.
- On a busy server, other updates can wait one packet longer when an item moves.
- On the client, a flag can go into a player for a short time before the server bounce arrives.
- A client without SkiFix140 can show a short stop, or a flag warp, before the server corrects it.
- A stock server records one "unknown command" line when a SkiFix140 client connects.
- We tested only DangerousCrossingLT and IceDaggerLT. We did not test vehicles or player feel.

Details: [docs/FINDINGS.md](docs/FINDINGS.md).
