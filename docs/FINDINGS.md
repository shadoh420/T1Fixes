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

Adding only trigger images does not leave solid collision exactly as it was. When a trigger fires,
`testImage` removes it by moving the last entry of the list into its slot. On stock that entry can
be a solid, which then moves forward; with the extra triggers at the end, a trigger moves instead,
so the later solids are tested in a different order than on stock. We measured no effect from this
(the 300 ski trials below).

**IceDagger (slow non-reg).** The flag sits in a channel 1.5 m below the hangar doorways, so a
capper comes down onto it from above. A real 1.40 client on a stock 1.11 server, flung in from the
doorways: a 55 m/s pass (about 53.7 m/s where it crossed the flag) with the feet 1.4 m above its
base missed on stock (the same flight in six directions, so one tick phase; 66/72 passes grabbed in
all). With SkiFix the same scripted flights grabbed (72/72); the logged paths of the two runs agree
to within about one tick's travel. Client-less passes on stock also missed at 50 m/s (along the
doorway axis only) and at 70 m/s with the feet 1.7 m up (6 of 12), and SkiFix grabbed those. So
the stock miss reaches down to about 50 m/s on this map. Why it starts lower here than on DangerousCrossing (height, approach
direction or tick phase) is not yet measured.

SkiFix also touches more grazing passes. In the client-less centre passes with the player 1.2 m to
the side of the flag, stock touched 4 of 16 directions at 30 and 50 m/s, and SkiFix 6 to 8 of 16.
Those passes graze the edge of the touch box, so on stock they depend on the tick phase.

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

These runs used SkiFix v5 and SkiFix140 v2. The bounce update and the client collision change they
test are the same in the current versions; the later priority and wall changes were not in them.
With 160 ms ping and loss the server fix alone did slightly better than
server and client together (worst 3.5 against 4.1 m). The client fix helped on the clean link,
where the server fix alone still had a 16.1 m worst error (a bounce the client calculated off a
player in a different place) and both together had 5.2 m.

With 160 ms ping and the server fix only, one of the 18 drops has no client samples, so that cell
covers 17 drops. Without the moving players, stock on a clean link stays within about 0.6 m on
average (worst 3.7 m); that run did not record whether the client window was in front.
Sending updates ten times a second instead was tried and rejected: the average error barely changed,
and every extra update added a visible 1–2 m correction (1 to 17 such snaps). That trial had no
moving players and did not record whether the client window was in front.

**Fix.**

- **Server:** after `Item::processCollision`, if the item's velocity changed by more than 3 m/s (a
  bounce or a hit, not ground sliding), mark position and velocity for sending at once. The
  once-a-second update also carries velocity.
- **Client (only with a SkiFix server):** the client's copies of items do not collide with players.
  The server sends the real bounce.

Grenades and mines are `Mine`, a subclass of `Item` with its own vtable. `Mine::initResources` calls
`Item::initResources`, so the client change covers them too, but `Mine::processCollision` calls
`Item::processCollision` directly, past the server hook. Up to v7 (release v1.4), a client grenade
therefore flew on through a player while the server's stopped there. v8 (release v1.5) sends the
same update from Mine's call. On 1.11 a grenade that hits a player does not bounce back: it stops
at the player and rests there in the air.

Measured with 16 grenades thrown at 12–30 m/s at a standing player 3 m away, on a clean link, with
a real client running SkiFix140 v5 (window in front for all samples). Every throw hit the player
on the server.

| | SkiFix v7 | SkiFix v8 |
|---|---|---|
| client copy past the server's: median / worst of the 16 throws | 1.9 / 3.0 m | 1.2 / 1.8 m |
| mean error over the whole flight | 0.61 m | 0.39 m |
| corrections over 1 m | 13 | 11 |
| time the client copy stayed over 0.3 m off: median / longest | 0.085 / 0.23 s | 0.04 / 0.14 s |

So on v7 the client was already corrected soon after the hit, by an update we did not trace, not
by the once-a-second update; the gain from v8 is smaller than we expected. On v8 the correction
comes about one packet after the hit; the remaining error is the grenade's travel in that time.
The same throws on a stock server, without a client, gave the same server paths (15 of 16
identical; in the other the grenade also stopped at the player).

**Queued behind other updates.** Each packet to a client holds about 500 bytes. The ghost manager
scores every pending update with `GameBase::getUpdatePriority`:

- in view: ×1.0;
- distance: ×0.4;
- sideways speed in view: ×0.4;
- type: ×0.2 (items 0.25, players 0.75);
- ownership: +0.2 when the client's own player owns the object (for example a flag it threw);
- +0.1 per packet already skipped.

It fills the packet from the top. A flag behind the player or far away scores about 0.05–0.2,
against over 1.0 for each player in view, so on a busy server its drop and bounce updates wait until
the skip bonus lifts them, ten or more packets. The client then shows the flag late, and jumps to
it. SkiFix adds 1.0 to the score of a moving item (the same as being in view); this changes the
order of updates, not their number.

| 60 moving players in view, flag thrown behind the client (12 throws, 8 of which moved) | stock | SkiFix |
|---|---|---|
| where the client first shows the flag (median / worst distance into its flight, 8 moving throws) | 9.3 / 10.8 m | 1.6 / 2.5 m |
| client against server afterwards (mean / worst), clocks aligned by best fit | 0.35 / 3.85 m | 0.1 / 0.9 m |

On stock the best clock fit is 362 ms later than the throw starts give, because the client starts
the flag late; the client copy then follows the server's path within 0.35 m on average. (Earlier
versions of this table gave 1.8 / 5.1 m for stock: the fit was limited to ±150 ms, and stock's
best fit lies outside it.)

In the SkiFix run the client window was in front for 70 of 71 samples; the one miss came after the
last throw had returned home. The SkiFix column has both the priority change and the bounce updates, so it does not show how much
of the gain is the priority change alone. The same throws were not run without the crowd.

## 4. Flag stuck on a wall (found in tests, not reported by players)

We found this in the source while we looked for the "flag warps into walls" reports, which we did
not reproduce. No player we asked knows of it. It needs a carrier who is almost still, in the air
and against a wall when the flag drops, so it is rare in play. A recorded demo on a stock server and
a stock client shows the flag stay 2.78 m above the floor until something moves it.

**Cause.** `SimMovement::testRestCondition` puts an object to rest when `contact` is set and its
velocity is below `forceSpeed * timeSlice * 2`. `SimMovement::processSurface` sets `contact` for any
surface the object moves into, walls included, and friction removes the sliding speed. A slow flag
touching only a wall therefore comes to rest in mid air. The zeroing of velocity there is commented
out, so a stuck flag still reports its last velocity.

**Measured** (DangerousCrossingLT, tank17 base, no client): 44 drops from the air next to 11 walls,
from a thrower held still 0.3 m from the wall, half thrown slowly (speed 10) and half fast. On stock,
18 of the 22 slow throws stayed in the air and fell as soon as they were moved: 11 about 2.9 m above
the floor with a corner inside the wall (they fell 2.3 to 2.8 m when woken), 7 lower down (they fell
0.6 to 0.84 m). With SkiFix, all 44 fell to the floor. Of 240 drops from the floor, 17 were up to 0.24 m apart on stock and SkiFix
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
| `processCollision` call in `stepPosition` | `0x505c3f` (`call [ecx+0xb8]`, eax this, edx &info; `target.p` at `[ebp+0x38]`) |
| Player vtable | `0x60fd88` (constructor store `0x40f78e`; `processCollision` at slot `0xb8`) |
| Fields | transform `+0x94` (`.p` at `+0xbc`), lVelocity `+0x194`, aVelocity `+0x1b8`, flags `+0x164` |
| Collision image | `SimCollisionImage` trigger flag at byte `+0xd` |
| Console | object `[0x6583c4]`; evaluate `0x5f41a8` (eax console, edx text, ecx echo, 2 stack args) |
| Item | vtable `0x61ad80`; `processCollision` `0x45199c` (slot `0xb8`); `throwSource` `+0x878` |
| Mine (grenades, mines) | vtable `0x61b270`; `processCollision` `0x4589ec` (slot `0xb8`), which calls `Item::processCollision` at `0x458bcd`; update priority slot 23 `0x61b2cc` |
| Vehicle | constructor: vtable `0x619e00` stored at `0x444fef`, type `0x20000000` (1 << 29) stored at `0x44500d` (type at `+0x48`) |
| Collision box | `getImageList` `0x506888` (slot `0xd0`), `buildCollisionBox` `0x506a84` (slot `0xc8`; box at the point joined with it moved by lVelocity × timeSlice, timeSlice at `+0x168`) |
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
| `stepPosition` escape pass | `0x52fef1` (`cmp eax, [ebp+0x204]`: on the pass equal to the count, \|v\|/50 is added to the z of the velocity that sets that pass's target, target = p + v' × the time left); skipped to `0x52ffda` |
| Fields | lVelocity `+0x1a8`, aVelocity `+0x1cc`, flags `+0x178`, retry count `+0x204` |
| Player vtable | `0x65cea4` (RTTI `.?AVPlayer@@`, locator `0x6a0d78`) |
| `onConnection(Accepted);` evals | pushes at `0x442b9b` and `0x44356d` |
| Console | object `[0x6e284c]`; `addVariable` `0x403560`; `evaluate` `0x403aa0` (both `ret 0x10`) |
| Item collision masks | server `[0x6d1974]`, client `[0x6d1978]` (both `0x20c00086`); loaded in `Item::initResources` at `0x49e3f0` (also run for `Mine`) into `+0x200`; read in `SimMovement::getImageList` `0x52f7a0` at `0x52f7b5` (Item and Mine slot `0xd0`) |
| Object type / net flags | type at `+0x50` (Item `0x200000` at `0x49df78`, Mine `0x4000000` at `0x4a061e`, Vehicle `0x20000000` at `0x4e59fd`); IsGhost = bit 1 of `+0x54` |
| Rest contact | `processSurface`: `contact = true` at `0x52e183` (`+0x208`), surface normal z at `[esp+0x20]`; Item vtable `0x65addc` |
| Terrain render state (Terrain2) | `[0x753d1c]`; lmaBuffer (9×9 of `{int r, g, b; float z}`) at `+0x5b60`; current block `+0x58b0` (block `+0xc` lightMap, `+0x10` dynamicLightMap, 4444); surface `+0x593c` |
| Lit square lightmap (LightFix140) | `prepareLighting` `0x5755b0` (runs for squares with flag 4 at `[esi+0xe]`): `expandLightMap` `0x574b20` (lixel n → 17n), steps `lmExpandHorz` `0x5744e0` / `lmExpandVert` `0x5745c0` (cdecl row, col, shift; `(next - this) >> shift`), lights `0x5746a0`, `collapseLightMap` called at `0x575648` (floors to 4 bits), then surface `+0x44` download and `+0x3c` set |
| Lightmap upload (OpenGL surface) | `+0x44` = `0x422380`; 16-bit bitmaps call `0x426fc0` at `0x4223b6`; create `0x426d40` → `0x426720` (internal format `GL_RGB5`, or `GL_RGB8` with `Use32BitTex` `[0x701aad]`; RGBA with `AlwaysRGBA` `[0x701aac]`); refresh `0x4269a0` (4444 → `(n << 4) \| 15` bytes, `glTexSubImage2D`) |

## 6. Test results

All runs used private loopback servers (never listed on the master server) on DangerousCrossingLT.
Ping and loss were added with clumsy (WinDivert). The flag-warp numbers are in section 3.

**Without a client.** 300 seeded ski trials: client-less light armour flung at 20–130 m/s across the
tank17 base, with stock and SkiFix servers run side by side. The stock server is deterministic.

| 300 trials | stock | SkiFix v2 and v3 | SkiFix v7 and v8 |
|---|---|---|---|
| dead stops | 30 | 12 | 13 |
| stopped only on stock | | 18 | 17 |
| stopped only with SkiFix | | 0 | 0 |
| one-tick speed jumps | 8 | 20 | 19 |
| stop-start jitter | 2 | 4 | 6 |

v8 gave the same positions as v7 in all 300 trials (one log line was missing in the v8 run). The
extra v7 stop is trial 111: with the fallback at rest it pauses for two ticks and then goes on at
its kept speed. Of the 13 stops, 8 follow the stock path up to the start of the stopping tick and 7
through its end; 7 trials with a stop are identical to stock from start to end. Those are position
comparisons: the 8 also stop on stock, so SkiFix does not cause them. The cause of the stops was
not examined.

Flag passes through flag1 on its stand, 16 tick phases per speed: stock grabbed 16/12/10 at
70/100/130 m/s; SkiFix grabbed 16/16/16, with no repeat touches.

**With a real 1.40 client connected.** The server drives the client's own player; the real flag
script decides each grab. The 18 ski paths are not a random sample: they are the client-less
trials that stopped on stock and not with SkiFix in an earlier 300-trial run, picked to see whether
a real client changes that. Over all 300 client-less trials the counts are in the table above.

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
client-only comparison. With v7 and SkiFix140 v4, and again with v8 and SkiFix140 v5, the server
results were the same (48/48 grabs, 1 of 18 ski paths stopped); the client counted 20 and 9
exhaustions kept, none as dead stops, so the count varies from run to run. In the v5 run the
client's `setRotation` call at `0x4bb34f` was read back and goes to the plugin (the v4 run did
not read that call). The counters
show only that the patch is active. A pass-by-pass comparison
of client and server has not been made, and the two binaries still do their sub-step arithmetic
differently.

## 7. Known limits

The limits listed for v1.5 are fixed in v1.6 (SkiFix v9, SkiFix140 v6), with one deliberate choice:

- **Copies received before the handshake.** SkiFix140 now clears player collision where an item
  or mine copy builds its collision list (`SimMovement::getImageList`, `0x52f7a0`), not when it is
  created, so copies the client had before the server answered are covered too. Test: the server
  held its answer until the client already had the grenade, then threw it 16 times at a standing
  player. With SkiFix140 v5 the client's grenade still stopped at the player (worst error 0.58 m, no
  correction over 1 m); with v6 it passed on as a copy without player collision does (worst 1.97 m,
  5 such corrections; the same throws with the answer on time gave 2.71 m and 4). Flags keep the
  v1.5 result: 18 drops past a moving player on a clean link, mean / worst 0.42 / 5.1 m (v1.5
  setup 0.49 / 5.2 m, server fix alone 0.80 / 16.1 m). On v1.6 the 16 grenades went less far past
  the player than on v1.5 (median 0.58 against 1.19 m, 4 against 11 corrections over 1 m). That
  test had no crowd, so its cause was not separated; on a crowded server the new grenade update
  ordering clearly helps (below).
- **The wall rule on the client.** The client copy of an item now follows the same rule as the
  server. (A stock client had already stayed within 0.05 m on average of a SkiFix server in the wall
  test.) With SkiFix140 v6 the same wall drops gave 0.04 m mean and 0.34 m worst (stock client:
  0.05 m and 0.34 m), so that test cannot show a gain; it shows the change does no harm.
- **Grenades and mines** now also get the update ordering for moving items. They keep the stock
  rest rule on purpose: on 1.11 a grenade that hits a player stops there and hangs in the air until
  it explodes, and a mine can rest against a wall. The wall rule would change where grenades go off.
- **Trigger images along the whole tick.** The extra trigger images now come from a cube reaching
  (s + 2 m/s)·dt from the tick's start on every axis, where s is the larger of the start and end
  speeds (the tick's target is the start plus their average times dt). That holds every path the
  tick can take, retry passes deflected sideways included. A collision response that speeds the
  player up can still send the rest of the tick past the cube; then the server also adds the
  trigger images along that pass (never one the tick already had, so a fired trigger cannot fire
  twice). How rare that is: in the 300 seeded ski flings (about 12,000 player ticks), one pass left
  the cube, and it crossed no trigger; the flag and IceDagger passes had none. Our Unity port also covers every point the tick can
  reach from its start, so heavy drag no longer leaves the start out, and the triggers that only the
  wide box finds go at the end of the list, so it starts in the native order (a fired trigger can
  still reorder later solids, as on the server).
- **Vehicles keep 3 collision passes** on the server and their stock passes on the client. Read
  from a live Scout: stock 3, v1.5 8, v1.6 3 (players: 3, 8, 8). 300 unpiloted Scout flings gave
  the same paths with 3 and with 8 passes, so we did not see a difference either way. On the
  client, a real 1.40 client piloting a Scout flung along 30 ski paths ran all 2,698 of its
  predicted vehicle steps through the stock passes (a test build counted them).
- **Grenade and mine update ordering.** 60 moving players in view, a grenade thrown behind the
  client 12 times: the client first showed the grenade a median 6.5 m into its flight (worst
  11.7 m, about 0.36 s late) on v1.5, and 0.9 m (worst 2.5 m, 0.04 s) on v1.6.

Still open:

- No test made a pass that bounces into a flag inside one tick, so the gain of the trigger cube is
  shown by its construction, not by a measurement, and the extra query after a collision response
  ran once in the tests and found no trigger. The flag, ski and IceDagger tests gave the same
  results as v1.5, and so did a real client with v6 on the v9 server (48/48 grabs, 1 of 18 ski
  paths stopped).
- The order in which solids are tested can still differ from stock on the server (section 2).
