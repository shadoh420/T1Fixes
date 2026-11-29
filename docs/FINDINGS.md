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

Andrew Moon found the same cause and the same remedy in 2008: in
[Tribes 1 Physics, Part Three: Collision](https://floodyberry.wordpress.com/2008/04/11/tribes-1-physics-part-three-collision/),
his collision loop allows 4 bumps per tick, and he notes that Tribes zeroes the velocity when they
run out, "this is where skibugs happen". He found that keeping the velocity and letting the next tick
dislodge the player works much better. His bounce adds a small constant push off the surface, and he
suspected that the loop can keep hitting the same surface. That fits the slope-and-wall case above.

**Advice for source ports.** In the exhaustion block:

```
flags.set(AtRest);
setTransform(transform);
lVelocity.set(0.0f, 0.0f, 0.0f);   // the ski bug: drop this for players
```

**But dropping that line alone is not safe.** After a failed `stepPosition`, `Player::updateMove`
calls `setRotation`, which runs `setPosition` at the retained pose. On stock the velocity is already
zero there, so its collision response cannot move the player. With the velocity kept, it can:

- `collideSurface` sets the target one tick ahead (`transform.p + v * timeSlice`), and the next pass
  forces it with `setTransform` without testing it;
- `stepSurface` uses `collisionTime = 1.0` there, so the target becomes `step + v * (timeSlice - 1)`,
  about 0.97 s of travel backwards, and `testPosition` has already left the image at the clear raised
  pose, so the next pass accepts it: a throw backwards through walls.

So keep the velocity but run that fallback at rest:

```
if (!Parent::stepPosition(tmat, 0.075f, 0.3f)) {
   Point3F kept = lVelocity;
   lVelocity.set(0, 0, 0);
   setRotation((RMat3F &) tmat, true);
   lVelocity = kept;
}
```

SkiFix v6 and SkiFix140 v3 (releases v1.0–v1.3) did not do this. In the 300 seeded ski trials, 4
trials took the forward step on v6 (one tick jumped from 45 to 71 m/s, another from 67 to 106 m/s,
up to about 1.3 m of untested travel); the large backward throw did not occur, but nothing prevented
it. v7 and SkiFix140 v4 run the fallback at rest; those 4 trials then had no such jumps, and one of
them (trial 111) pauses for two ticks and goes on at its kept speed.

This is server-side physics: a client-only change only alters local prediction. Raising the retry
count helps but can't remove the bug, since speed decides how many faces one tick crosses. A fuller
fix is to re-clip against every face hit this tick (re-enable the `#if 0` loop, or slide along the
crease of the two faces), so the wedge case settles in one pass.

## 2. Flag non-reg at speed

**Cause.** `stepPosition` builds its list of objects to test once per tick with
`getImageList(target.p)`. `buildCollisionBox` puts the player box at the **end** of the tick and
extends it forward by v·dt. The start of the tick's path is not covered. Terrain and interiors are
big enough to be caught anyway. Small objects (flags, dropped items, other players, deployables) are
only tested if they sit within about one box width of the tick's end point. A straight pass can then
skip the flag at some tick phases: on DangerousCrossing none missed at 70 m/s and some did at
100 m/s (the onset between them was not measured).

The same gap lets fast players pass through each other and through dropped packs and weapons.

**Advice for source ports.** Build the query box over the whole move, for example the union of the
box at `transform.p` and at `target.p` (plus v·dt if you keep the forward part). In T1 one list holds
both solid and trigger images. Widening it for everything also makes fast players collide with small
shapes they used to pass through, so to change only touches, add just the extra trigger images
(what SkiFix does). This also has to run on the server, which decides flag touches.

**IceDagger (slow non-reg).** The flag sits in a channel 1.5 m below the hangar doorways, so a
capper comes down onto it from above. A real 1.40 client on a stock 1.11 server, flung in from the
doorways: a 55 m/s pass (about 53.7 m/s where it crossed the flag) with the feet 1.4 m above its
base missed on stock (the same flight in six directions, so one tick phase; 66/72 passes grabbed in
all). With SkiFix the same scripted flights grabbed (72/72); the logged paths of the two runs agree
to within about one tick's travel. Client-less passes on stock also missed at 50 m/s (along the
doorway axis only) and at 70 m/s with the feet 1.7 m up (6 of 12), and SkiFix grabbed those. So
the stock miss reaches down to about 50 m/s on this map. Why it starts lower here than on DangerousCrossing (height, approach
direction or tick phase) is not yet measured.

Also: `GameBase::scriptOnCollision` calls a script at most once per second for each toucher
(`TimerCollisionTimeout = 1.0`), keyed by object pointer. A refused touch (for example outside the
mission area) blocks that player for a second, and a new object at a reused address inherits the
timer. SkiFix leaves this unchanged.

## 3. Flag warp

**Cause.** While an item moves, `Item::serverProcess` sends clients only its position, once a second.
Velocity goes out only on a throw. Between updates each client simulates its own copy. Latency on its
own only delays that copy (the client stays a steady delay behind, with no jumps). A warp needs the
two copies to split:

- **A player in a different place.** Items collide with players on both sides, but a player is never
  in exactly the same place on the client as on the server. One copy bounces off the player and the
  other flies on.
- **A lost packet.**

The client then flies the wrong way for up to a second until the next position update snaps it back.

**Measured** (18 fast flag drops near the tank17 base, a moving player crossing each drop's path; the
client's copy was read from client memory and compared with the server's at the same time):

| | stock | server fix only | server + client fix |
|---|---|---|---|
| clean link: mean / worst error | 1.8 m / 16.9 m | 0.8 m / 16.1 m | 0.5 m / 5.2 m |
| 160 ms ping, 2% loss: mean / worst | 1.6 m / 15.7 m | 0.6 m / 3.5 m | 0.6 m / 4.1 m |
| 160 ms ping, 2% loss: biggest snaps | 16.3, 14.5, 7.5 m | 3.6, 1.7, 1.3 m | 4.0, 3.7, 2.4 m |

With 160 ms ping and the server fix only, one of the 18 drops has no client samples, so that cell
covers 17 drops. Without the moving players, stock on a clean link stays within about 0.6 m on
average (worst 3.7 m); that run did not record whether the client window was in front.
Sending updates ten times a second instead was tried and rejected: the average error barely changed,
and every extra update added a visible 1–2 m correction (1 to 17 such snaps).

**Fix.**

- **Server:** after `Item::processCollision`, if the item's velocity changed by more than 3 m/s (a
  bounce or a hit, not ground sliding), mark position and velocity for sending at once. The
  once-a-second update also carries velocity.
- **Client (only with a SkiFix server):** the client's copies of items do not collide with players.
  The server sends the real bounce.

**Queued behind other updates.** Each packet to a client holds about 500 bytes. The ghost manager
scores every pending update with `GameBase::getUpdatePriority`:

- in view: ×1.0;
- distance: ×0.4;
- sideways speed in view: ×0.4;
- type: ×0.2 (items 0.25, players 0.75);
- +0.1 per packet already skipped.

It fills the packet from the top. A flag behind the player or far away scores about 0.05–0.2,
against over 1.0 for each player in view, so on a busy server its drop and bounce updates wait until
the skip bonus lifts them, ten or more packets. The client then shows the flag late, and jumps to
it. SkiFix adds 1.0 to the score of a moving item (the same as being in view); this changes the
order of updates, not their number.

| 60 moving players in view, flag thrown behind the client (12 throws, 8 of which moved) | stock | SkiFix |
|---|---|---|
| where the client first shows the flag (median / worst distance into its flight, 8 moving throws) | 9.3 / 10.8 m | 1.6 / 2.5 m |
| client against server afterwards (mean / worst) | 1.8 / 5.1 m | 0.1 / 0.9 m |

In the SkiFix run the client window was in front for 70 of 71 samples; the one miss came after the
last throw had returned home. The SkiFix column has both the priority change and the bounce updates, so it does not show how much
of the gain is the priority change alone. The same throws were not run without the crowd.

## 4. Flag stuck on a wall (found in tests, not reported by players)

We found this in the source while we looked for the "flag warps into walls" reports, which we did
not reproduce. No player we asked knows of it. It needs a carrier who is almost still, in the air
and against a wall when the flag drops, so it is rare in play. A recorded demo on a stock server and
a stock client shows the flag stay 2.4 m above the floor until something moves it.

**Cause.** `SimMovement::testRestCondition` puts an object to rest when `contact` is set and its
velocity is below `forceSpeed * timeSlice * 2`. `SimMovement::processSurface` sets `contact` for any
surface the object moves into, walls included, and friction removes the sliding speed. A slow flag
touching only a wall therefore comes to rest in mid air. The zeroing of velocity there is commented
out, so a stuck flag still reports its last velocity.

**Measured** (DangerousCrossingLT, tank17 base): 44 drops from the air next to 11 walls. On stock,
11 flags (all those dropped slowly while moving along or away from the wall) stayed in the air 2.9 m
above the floor with a corner inside the wall, and fell as soon as they were moved. With SkiFix, all
44 fell to the floor. Of 240 drops from the floor, 17 were up to 0.24 m apart on stock and SkiFix
at the 3 s check; after the wake probe all 240 were within 0.03 m (39 of them still not at rest, on
both builds, so these are not all final resting places).

**Fix.** For items only, `processSurface` sets `contact` only for a surface that can hold the item
(normal z of at least 0.2). A wall still blocks the item; it just keeps falling.

**Not reproduced:** a flag thrown from inside a wall. `Item::throwObject` places the flag with
`setPos` and no collision test, and a box whose centre is past an interior plane gets no response.

## 5. Addresses

### 1.11 server (`Tribes.exe`, 2,632,192 bytes)

| What | Address / offset |
|---|---|
| `SimMovement::stepPosition` | `0x505a3c` (called from `Player::updateMove`, `0x4163a8`) |
| Retry loop | `0x505ccb`, compares `[this+0x1f0]` |
| `stepPosition` exhaustion | AtRest `0x505cdf`; lVelocity zeroed `0x505cf6..0x505d09` |
| `setPosition` exhaustion | `0x5059c8`; lVelocity zeroed `0x5059d2..0x5059e5` |
| Retry count store | `0x504594` (`mov [ebx+0x1f0], 3`, immediate at `0x50459a`) |
| `updateMove` fallback | `0x4163bc` (`call 0x505720` = `SimMovement::setRotation`, eax this, edx &mat, cl force), after the failed `stepPosition` |
| `getImageList` call | `0x505aea` (virtual `+0xd0`), args `edx = &target.p`, `ecx = &list` |
| Player vtable | `0x60fd88` (constructor store `0x40f78e`; `processCollision` at slot `0xb8`) |
| Fields | transform `+0x94` (`.p` at `+0xbc`), lVelocity `+0x194`, aVelocity `+0x1b8`, flags `+0x164` |
| Collision image | `SimCollisionImage` trigger flag at byte `+0xd` |
| Console | object `[0x6583c4]`; evaluate `0x5f41a8` (eax console, edx text, ecx echo, 2 stack args) |
| Item | vtable `0x61ad80`; `processCollision` `0x45199c` (slot `0xb8`); `throwSource` `+0x878` |
| Item update | once-a-second update `0x451729` (`fadd [0x61aca0]` = 1.0, `setMaskBits(8)` at `0x45172f`) |
| Item masks | Position `0x8`, Rotation `0x10`, Velocity `0x20`; `setMaskBits` `0x50a3e8` (eax this, edx mask) |
| Update priority | `GameBase::getUpdatePriority` `0x4488e8` (eax this, edx camInfo, ecx mask, [esp+4] skips, `ret 4`); Item vtable slot 23 (`0x61addc`) |
| Rest contact | `SimMovement::processSurface` `0x506f44`; `contact = true` at `0x506f7c` (`contact` at `+0x1f4`); surface normal at `[ebp+0xc]` |

### 1.40 client (`Tribes.exe`, 3,031,040 bytes)

| What | Address / offset |
|---|---|
| Retry count store | `0x52eb7c` (`mov [esi+0x204], 3`; TribesXT patches `0x52eb82`) |
| `setPosition` retry compare / exhaustion | `0x52fcee` / `0x52fcf8` |
| `stepPosition` retry load / exhaustion | `0x5301f9` / `0x530215` (the loop runs while passes < count + 1) |
| `updateMove` fallback | `0x4bb34f` (`call 0x5305b0` = `setRotation`, thiscall, `ret 8`), after the failed `stepPosition` |
| `stepPosition` escape pass | `0x52fef1` (`cmp eax, [ebp+0x204]`: on the pass equal to the count, the target is nudged up by \|v\|/50) |
| Fields | lVelocity `+0x1a8`, aVelocity `+0x1cc`, flags `+0x178`, retry count `+0x204` |
| Player vtable | `0x65cea4` (RTTI `.?AVPlayer@@`, locator `0x6a0d78`) |
| `onConnection(Accepted);` evals | pushes at `0x442b9b` and `0x44356d` |
| Console | object `[0x6e284c]`; `addVariable` `0x403560`; `evaluate` `0x403aa0` (both `ret 0x10`) |
| Item collision masks | server `[0x6d1974]`, client `[0x6d1978]` (both `0x20c00086`); loaded in `Item::initResources` at `0x49e3f0` |

## 6. Test results

All runs used private loopback servers (never listed on the master server) on DangerousCrossingLT.
Ping and loss were added with clumsy (WinDivert). The flag-warp numbers are in section 3.

**Without a client.** 300 seeded ski trials: client-less light armour flung at 20–130 m/s across the
tank17 base, with stock and SkiFix servers run side by side. The stock server is deterministic.

| 300 trials | stock | SkiFix |
|---|---|---|
| dead stops | 30 | 12 |
| stopped only on stock | | 18 |
| stopped only with SkiFix | | 0 |
| one-tick speed jumps | 8 | 20 |
| stop-start jitter | 2 | 4 |

Of SkiFix's 12 remaining stops, 8 follow the stock path up to the start of the stopping tick and 7
through its end; 7 trials with a stop are identical to stock from start to end. Those are position
comparisons: the 8 also stop on stock, so SkiFix does not cause them. The cause of all 12 stops was
not examined.

Flag passes through flag1 on its stand, 16 tick phases per speed: stock grabbed 16/12/10 at
70/100/130 m/s; SkiFix grabbed 16/16/16, with no repeat touches.

**With a real 1.40 client connected.** The server drives the client's own player; the real flag
script decides each grab.

| | stock | SkiFix |
|---|---|---|
| flag grabs at 70 / 100 / 130 m/s | 16 / 13 / 9 | 16 / 16 / 16 |
| grab messages seen on the client | 38 | 48 |
| ski paths with a dead stop (of 18) | 16 | 1 |

With SkiFix140 v1 on that client against a SkiFix v4 server, the handshake switched it on, and it
predicted 11 player exhaustions with velocity kept and none as dead stops. Against a stock server
the same client stayed off: it predicted 12 dead stops, as stock 1.40 does, and the server results
were identical to the stock run. The stock server logged `remoteSkiFixHello: Unknown command.` once
for the connect.

SkiFix140 v1/v2 did not match the server exactly: when active, the client ran 9 `stepPosition`
passes with 1.40's escape nudge on the fourth, while the SkiFix server runs 8 passes and has no
escape pass. v3 runs 8 passes and skips the escape pass when active (checked in the 1.40 code). In
the same test with a v3 client and the current (v6) server, the client predicted 17 exhaustions with
velocity kept and none as dead stops, and the server results matched the v1/v4 run (16/16/16 grabs,
1 of 18 ski paths stopped). Both plugins changed between those runs, so 11 against 17 is not a
client-only comparison. The counters show only that the patch is active. A pass-by-pass comparison
of client and server has not been made, and the two binaries still do their sub-step arithmetic
differently.
