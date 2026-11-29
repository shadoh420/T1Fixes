# Findings

Read from the Darkstar/Tribes source and checked against the real 1.11 and 1.40 binaries with
capstone. 1.11 is Borland-built (register calling convention, `this` in eax). 1.40 is MSVC-built
(thiscall).

## 1. Ski bug (dead stop at speed)

**Cause.** `SimMovement::stepPosition` (end of `simMovement.cpp`) walks one 32 ms tick in sub-steps
of 0.3 m, then 0.075 m after the first hit. Every collision response costs one retry pass. When the
passes run out, it keeps the last clear position, sets AtRest and **zeroes `lVelocity`** (and
`aVelocity`). 1.11 allows 3 passes (`DefaultCollisionRetryCount`). The released 1.40 adds an escape
pass, and TribesXT's client `skiBugFix` raises the count to 8. Either way the zeroing is still there,
and a 1.11 server still runs 3 passes.

What exhausts the passes:

- **Valley floors at speed.** At 130 m/s one tick is 4.2 m and can cross four terrain faces, each
  tilted further uphill. That is four velocity changes and four passes. This is the "tick rate" part:
  the faster you go, the more faces fit in one tick.
- **A slope meeting a wall** (or a sharp crease) more than 90° apart. Clipping against one face
  pushes the velocity into the other. The re-clip against earlier faces is disabled (`#if 0` in
  `Player::collideSurface`), so the two faces bounce the velocity back and forth until the passes
  run out. Seen at 15–130 m/s on DangerousCrossing's bridge.

`SimMovement::setPosition` (run by `setRotation` after a failed step) has the same exhaustion block.
Once `stepPosition` keeps the velocity, that block can exhaust too, so patch both.

**Advice for source ports.** In the exhaustion block:

```
flags.set(AtRest);
setTransform(transform);
lVelocity.set(0.0f, 0.0f, 0.0f);   // the ski bug: drop this for players
```

This is server-side physics: a client-only change only alters local prediction. Raising the retry
count helps but can't remove the bug, since speed decides how many faces one tick crosses. A fuller
fix is to re-clip against every face hit this tick (re-enable the `#if 0` loop, or slide along the
crease of the two faces), so the wedge case settles in one pass.

## 2. Flag non-reg at speed

**Cause.** `stepPosition` builds its list of objects to test once per tick with
`getImageList(target.p)`. `buildCollisionBox` puts the player box at the **end** of the tick and
extends it forward by v·dt. The start of the tick's path is not covered. Terrain and interiors are
big enough to be caught anyway. Small objects (flags, dropped items, other players, deployables) are
only tested if they sit within about one box width of the tick's end point. Above roughly 75 m/s a
straight pass can skip the flag at some tick phases.

The same gap lets fast players pass through each other and through dropped packs and weapons.

**Advice for source ports.** Build the query box over the whole move, for example the union of the
box at `transform.p` and at `target.p` (plus v·dt if you keep the forward part). In T1 one list holds
both solid and trigger images. Widening it for everything also makes fast players collide with small
shapes they used to pass through, so to change only touches, add just the extra trigger images
(what SkiFix does). This also has to run on the server, which decides flag touches.

Also: `GameBase::scriptOnCollision` calls a script at most once per second for each toucher
(`TimerCollisionTimeout = 1.0`), keyed by object pointer. A refused touch (for example outside the
mission area) blocks that player for a second, and a new object at a reused address inherits the
timer. SkiFix leaves this unchanged.

## 3. Flag warping (from source, not reproduced)

- **Client-side warp.** `Item::serverProcess` sends an item's position once a second and its velocity
  only on a throw. The client simulates its own copy at frame time, so the two copies drift and the
  client snaps to the server's position each second.
- **Into sealed geometry.** `Item::throwObject` places the flag with `setPos` and no collision test.
  A box whose centre is already past an interior plane gets no response. An item whose tick runs out
  of passes freezes where it is, by the same rule as the ski bug.

## 4. Addresses

### 1.11 server (`Tribes.exe`, 2,632,192 bytes)

| What | Address / offset |
|---|---|
| `SimMovement::stepPosition` | `0x505a3c` (called from `Player::updateMove`, `0x4163a8`) |
| Retry loop | `0x505ccb`, compares `[this+0x1f0]` |
| `stepPosition` exhaustion | AtRest `0x505cdf`; lVelocity zeroed `0x505cf6..0x505d09` |
| `setPosition` exhaustion | `0x5059c8`; lVelocity zeroed `0x5059d2..0x5059e5` |
| Retry count store | `0x504594` (`mov [ebx+0x1f0], 3`, immediate at `0x50459a`) |
| `getImageList` call | `0x505aea` (virtual `+0xd0`), args `edx = &target.p`, `ecx = &list` |
| Player vtable | `0x60fd88` (constructor store `0x40f78e`; `processCollision` at slot `0xb8`) |
| Fields | transform `+0x94` (`.p` at `+0xbc`), lVelocity `+0x194`, aVelocity `+0x1b8`, flags `+0x164` |
| Collision image | `SimCollisionImage` trigger flag at byte `+0xd` |
| Console | object `[0x6583c4]`; evaluate `0x5f41a8` (eax console, edx text, ecx echo, 2 stack args) |

### 1.40 client (`Tribes.exe`, 3,031,040 bytes)

| What | Address / offset |
|---|---|
| Retry count store | `0x52eb7c` (`mov [esi+0x204], 3`; TribesXT patches `0x52eb82`) |
| `setPosition` retry compare / exhaustion | `0x52fcee` / `0x52fcf8` |
| `stepPosition` retry load / exhaustion | `0x5301f9` / `0x530215` |
| Fields | lVelocity `+0x1a8`, aVelocity `+0x1cc`, flags `+0x178`, retry count `+0x204` |
| Player vtable | `0x65cea4` (RTTI `.?AVPlayer@@`, locator `0x6a0d78`) |
| `onConnection(Accepted);` evals | pushes at `0x442b9b` and `0x44356d` |
| Console | object `[0x6e284c]`; `addVariable` `0x403560`; `evaluate` `0x403aa0` (both `ret 0x10`) |

## 5. Test results

All runs used private loopback servers (never listed on the master server) on DangerousCrossingLT.

**Without a client.** 300 seeded ski trials: client-less light armour flung at 20–130 m/s across the
tank17 base, with stock and SkiFix servers run side by side. The stock server is deterministic.

| 300 trials | stock | SkiFix |
|---|---|---|
| dead stops | 30 | 12 |
| stopped only on stock | | 18 |
| stopped only with SkiFix | | 0 |
| one-tick speed jumps | 8 | 20 |
| stop-start jitter | 2 | 4 |

8 of SkiFix's 12 remaining stops are on the same paths as stock (wall hits).

Flag passes through flag1 on its stand, 16 tick phases per speed: stock grabbed 16/12/10 at
70/100/130 m/s; SkiFix grabbed 16/16/16, with no repeat touches.

**With a real 1.40 client connected.** The server drives the client's own player; the real flag
script decides each grab.

| | stock | SkiFix |
|---|---|---|
| flag grabs at 70 / 100 / 130 m/s | 16 / 13 / 9 | 16 / 16 / 16 |
| grab messages seen on the client | 38 | 48 |
| ski paths with a dead stop (of 18) | 16 | 1 |

With SkiFix140 on that client against a SkiFix server, the handshake switched it on, and it
predicted 11 player exhaustions with velocity kept and none as dead stops. Against a stock server
the same client stayed off: it predicted 12 dead stops, as stock 1.40 does, and the server results
were identical to the stock run. The stock server logged `remoteSkiFixHello: Unknown command.` once
for the connect.
