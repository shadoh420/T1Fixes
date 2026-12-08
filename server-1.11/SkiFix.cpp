// SkiFix: Tribes 1.11 server plugin for mem.dll's PluginLoader (stock 1.11 Tribes.exe).
//
// The ski bug: SimMovement::stepPosition walks each 32 ms tick in sub-steps and every collision
// response costs a retry pass. When the passes run out it keeps the last clear position and sets
// lVelocity to zero, so a fast skier crossing several terrain faces in one tick, or wedged between
// a slope and a wall, stops dead. SimMovement::setPosition (run by setRotation after a failed step)
// has the same block. This plugin skips that zeroing for players only; items, flags, vehicles and
// debris keep the native behaviour. Position handling is unchanged: the setRotation fallback after a
// failed step still runs with zero velocity, as on stock (see FallbackThunk). It also raises the passes per
// tick from 3 to 8 for every moving object but vehicles, so most pockets resolve inside the tick; without that,
// an exhausted tick leaves the player in place for one tick and tight pockets release in bursts.
//
// Flag non-reg at speed: a player's per-tick candidate list also covers the start of the tick,
// for trigger images only (flags, dropped items, station triggers); see ImageListThunk.
//
// Install: copy SkiFix.dll to plugins\ and add  $PluginLoader::SkiFix = True;  to
// plugins\scripts\PluginLoader.cs. Every byte it relies on is checked first; on any mismatch it
// changes nothing and declines to load (mem.dll then unloads it).
//
// Build: build.cmd (32-bit, static CRT).

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace {

const DWORD PlayerVtable = 0x60fd88;           // stored by Player's constructor (0x40f78e)
const DWORD PlayerProcessCollision = 0x416598; // its vtable slot 0xb8, which stepPosition calls

// lea eax,[ebx+0x194]; xor edx,edx; xor ecx,ecx; mov [eax],edx; xor edx,edx;
// mov [eax+4],ecx; mov [eax+8],edx        -> lVelocity = 0 (ebx = this)
const BYTE ZeroVelocity[20] = {0x8d, 0x83, 0x94, 0x01, 0x00, 0x00, 0x33, 0xd2, 0x33, 0xc9,
                               0x89, 0x10, 0x33, 0xd2, 0x89, 0x48, 0x04, 0x89, 0x50, 0x08};
// The next instruction, lea eax,[ebx+0x1b8] (aVelocity = 0), re-zeroes eax/ecx/edx itself.
const BYTE NextInstruction[6] = {0x8d, 0x83, 0xb8, 0x01, 0x00, 0x00};
const BYTE PlayerVtableStore[6] = {0xc7, 0x03, 0x88, 0xfd, 0x60, 0x00}; // mov [ebx],0x60fd88

struct Site { DWORD at; const char* name; };
const Site Sites[] = {{0x505cf6, "SimMovement::stepPosition"}, {0x5059d2, "SimMovement::setPosition"}};

// Player::updateMove: if (!stepPosition(tmat)) setRotation(tmat, true). On stock, stepPosition has
// just zeroed lVelocity, so setPosition's collision response cannot move the player. With the velocity
// kept, it could: collideSurface sets the target one tick ahead and the next pass forces it untested,
// and stepSurface (collisionTime 1.0 there) sets it to step - 0.968 * v, so a fast player could be
// thrown back through walls. The fallback therefore runs with lVelocity zero, then gets it back.
// lea edx,[esp+0x1f4]; mov cl,1; mov eax,ebx; call 0x505720 (SimMovement::setRotation, eax = this)
const DWORD FallbackCall = 0x4163bc;
const BYTE FallbackCallNative[16] = {0x8d, 0x94, 0x24, 0xf4, 0x01, 0x00, 0x00, 0xb1, 0x01, 0x8b, 0xc3,
                                     0xe8, 0x5f, 0xf3, 0x0e, 0x00};
DWORD SetRotationTarget = 0x505720;

// Called in place of setRotation with Borland registers: eax = this, edx = &mat, cl = force.
__declspec(naked) void FallbackThunk()
{
    __asm {
        push ebx
        mov ebx, eax
        push dword ptr [ebx + 0x19c]
        push dword ptr [ebx + 0x198]
        push dword ptr [ebx + 0x194]
        mov dword ptr [ebx + 0x194], 0
        mov dword ptr [ebx + 0x198], 0
        mov dword ptr [ebx + 0x19c], 0
        call dword ptr [SetRotationTarget]      // eax, edx, ecx unchanged; keeps ebx
        pop dword ptr [ebx + 0x194]
        pop dword ptr [ebx + 0x198]
        pop dword ptr [ebx + 0x19c]
        pop ebx
        ret                                     // al = setRotation's result
    }
}

// SimMovement constructor: mov dword ptr [ebx+0x1f0],3 (collisionRetryCount). Raised to 8 for
// moving objects, as TribesXT's 1.40 skiBugFix does, so most pockets resolve inside the tick
// instead of exhausting. Objects built before the plugin activates keep 3.
const DWORD RetryCountStore = 0x504594;
const BYTE RetryCountNative[10] = {0xc7, 0x83, 0xf0, 0x01, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00};
const BYTE RetryCount = 8;

// Vehicles keep the stock 3 passes (not tested with 8). The Vehicle constructor runs after the
// SimMovement one and sets type = VehicleObjectType (1 << 29); the count is put back right there.
// mov dword ptr [ebx], 0x619e00 (Vehicle vtable) ... mov dword ptr [ebx+0x48], 0x20000000
const DWORD VehicleVtableStore = 0x444fef;
const BYTE VehicleVtableStoreNative[6] = {0xc7, 0x03, 0x00, 0x9e, 0x61, 0x00};
const DWORD VehicleTypeStore = 0x44500d;
const BYTE VehicleTypeStoreNative[7] = {0xc7, 0x43, 0x48, 0x00, 0x00, 0x00, 0x20};
DWORD VehicleResume = 0x445014;

__declspec(naked) void VehicleRetryThunk()
{
    __asm {
        mov dword ptr [ebx + 0x48], 0x20000000
        mov dword ptr [ebx + 0x1f0], 3
        jmp dword ptr [VehicleResume]
    }
}

// Flag non-reg at speed: stepPosition builds its candidate list once per tick with the virtual
// getImageList(&target.p, &list), a box at the tick's end extended forward by v*dt, so the start of a
// fast tick is never tested against small objects. For players, the hook adds the trigger images
// (flags, dropped items, station triggers) from a cube reaching (s + 2 m/s) * dt from the tick's
// start on every axis, s the larger of the start and end speeds, which holds every path the tick
// can take, retry passes deflected sideways included. A collision response that speeds the player
// up can send the rest of the tick past that cube; then the triggers along that pass are added
// too (ResponseThunk), never one this tick already had, so a fired trigger cannot fire twice. No solid image is added, but the order of the solids can change: when a trigger fires,
// testImage removes it by moving the list's last entry into its slot (swap and pop). On stock that
// entry can be a solid, which then moves forward; with the extra triggers at the end, a trigger
// moves instead, so later solids are tested in a different order. No effect was measured.
// lea ecx,[ebp-0x48] (&info.imageList); lea edx,[ebp+0x38] (&target.p); call [esi+0xd0]
const DWORD ImageListCall = 0x505aea;
const BYTE ImageListCallNative[12] = {0x8d, 0x4d, 0xb8, 0x8d, 0x55, 0x38, 0xff, 0x96, 0xd0, 0x00, 0x00, 0x00};
// getImageList builds its box with buildCollisionBox (0x506a84): the box at the point, joined with
// that box moved by lVelocity * timeSlice (timeSlice at +0x168).
const BYTE BuildCollisionBoxTimeSlice[6] = {0x8b, 0x96, 0x68, 0x01, 0x00, 0x00}; // at 0x506aa0
const float TriggerReachMargin = 2.0f;  // m/s: speed a collision response or a tick's forces can add

// Darkstar Vector<SimMovement::ObjectImage>; SimCollisionImage::trigger is the byte at +0xd
// (testImage 0x506c97).
struct ObjectImage { void* object; BYTE* image; };
struct ImageVector { int count; int size; short block; short flags; ObjectImage* array; };

extern "C" void __cdecl KeepNewTriggers(ImageVector* list, int firstNew)
{
    int kept = firstNew;
    for (int i = firstNew; i < list->count; i++)
    {
        ObjectImage entry = list->array[i];
        if (!entry.image || !entry.image[0xd]) continue;
        bool duplicate = false;
        for (int j = 0; j < kept && !duplicate; j++)
            duplicate = list->array[j].object == entry.object && list->array[j].image == entry.image;
        if (!duplicate) list->array[kept++] = entry;
    }
    list->count = kept;
}

// getImageList(this, &point, list) with Borland registers (eax, edx, ecx), callable from C.
__declspec(naked) void __cdecl GetImageList(void*, const float*, ImageVector*)
{
    __asm {
        push ebx
        push esi
        push edi
        push ebp
        mov eax, [esp + 20]
        mov edx, [esp + 24]
        mov ecx, [esp + 28]
        mov esi, [eax]
        call dword ptr [esi + 0xd0]
        pop ebp
        pop edi
        pop esi
        pop ebx
        ret
    }
}

// Appends the trigger images in the cube around the tick's start: getImageList from the cube's low
// corner with lVelocity set to 2 * reach / timeSlice on every axis, then lVelocity put back. The
// target is start + (v0 + v) / 2 * dt (SimMovement::updatePosition), so the start speed is
// |2 (target - start) / dt - v|; the reach uses the larger of that and |v|.
// The player tick in progress: its stepPosition frame (&target.p), image list, the region its
// trigger images cover (positions, before the box extents), and every trigger image put in the list
// this tick, so a trigger that fired (testImage removes it) is never added again.
struct Tick
{
    BYTE* self;
    const float* target;
    ImageVector* list;
    float low[3], high[3];
    int seenCount;
    ObjectImage seen[64];
};
Tick tick;
// Plugins activate before the server config turns on console.log, so the load line waits for the first player tick.
bool announce = false;
void Evaluate(const char*);
#ifdef SKIFIX_TRACE
int traceExtended, traceAdded;
#endif

void RememberTriggers(const ImageVector* list, int first)
{
    for (int i = first; i < list->count && tick.seenCount < _countof(tick.seen); i++)
        if (list->array[i].image && list->array[i].image[0xd]) tick.seen[tick.seenCount++] = list->array[i];
}

// Keeps the trigger images from list[first..] that this tick has not had yet.
int KeepUnseenTriggers(ImageVector* list, int first)
{
    int kept = first;
    for (int i = first; i < list->count; i++)
    {
        ObjectImage entry = list->array[i];
        if (!entry.image || !entry.image[0xd]) continue;
        bool known = false;
        for (int j = 0; j < tick.seenCount && !known; j++)
            known = tick.seen[j].object == entry.object && tick.seen[j].image == entry.image;
        for (int j = first; j < kept && !known; j++)
            known = list->array[j].object == entry.object && list->array[j].image == entry.image;
        if (!known) list->array[kept++] = entry;
    }
    list->count = kept;
    return kept - first;
}

// getImageList for the box from point a to point b (lVelocity set to (b - a) / timeSlice meanwhile).
void QueryBox(BYTE* self, const float* a, const float* b, ImageVector* list)
{
    float* v = (float*)(self + 0x194);
    const float dt = *(const float*)(self + 0x168);
    const float kept[3] = {v[0], v[1], v[2]};
    for (int i = 0; i < 3; i++) v[i] = dt > 0 ? (b[i] - a[i]) / dt : 0;
    GetImageList(self, a, list);
    v[0] = kept[0]; v[1] = kept[1]; v[2] = kept[2];
}

extern "C" void __cdecl AddTickTriggers(BYTE* self, const float* target, ImageVector* list)
{
    const float* v = (const float*)(self + 0x194);
    const float* p = (const float*)(self + 0xbc);   // transform.p (transform at +0x94, p at +0x28)
    const float dt = *(const float*)(self + 0x168);
    float start[3];
    for (int i = 0; i < 3; i++) start[i] = dt > 0 ? 2 * (target[i] - p[i]) / dt - v[i] : v[i];
    const float startSpeed = sqrtf(start[0] * start[0] + start[1] * start[1] + start[2] * start[2]);
    const float endSpeed = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const float speed = (startSpeed > endSpeed ? startSpeed : endSpeed) + TriggerReachMargin;
    const float reach = speed * dt;
    if (announce) { announce = false; Evaluate("echo(\"SkiFix v10 active: players get 8 collision passes per tick\");"); }
    tick.self = self; tick.target = target; tick.list = list; tick.seenCount = 0;
    for (int i = 0; i < 3; i++) { tick.low[i] = p[i] - reach; tick.high[i] = p[i] + reach; }
    RememberTriggers(list, 0);                       // the native list's own triggers
    const int first = list->count;
    QueryBox(self, tick.low, tick.high, list);
    KeepNewTriggers(list, first);
    RememberTriggers(list, first);
}

// After a collision response in stepPosition: the next pass runs from transform.p to the target the
// response set. A response can speed the player up, so that segment can leave the region queried at
// the tick's start; then the trigger images along it are added too, and the region grows.
extern "C" void __cdecl AfterResponse(BYTE* self, const float* target)
{
    if (self != tick.self || target != tick.target) return;  // not the player tick being stepped
    const float* p = (const float*)(self + 0xbc);
    bool inside = true;
    for (int i = 0; i < 3 && inside; i++)
        inside = p[i] >= tick.low[i] && p[i] <= tick.high[i] && target[i] >= tick.low[i] && target[i] <= tick.high[i];
    if (inside) return;
    ImageVector* list = tick.list;
    const int first = list->count;
    QueryBox(self, p, target, list);
    const int added = KeepUnseenTriggers(list, first);
    RememberTriggers(list, first);
    for (int i = 0; i < 3; i++)
    {
        float lo = p[i] < target[i] ? p[i] : target[i], hi = p[i] < target[i] ? target[i] : p[i];
        if (lo < tick.low[i]) tick.low[i] = lo;
        if (hi > tick.high[i]) tick.high[i] = hi;
    }
#ifdef SKIFIX_TRACE
    traceExtended++;
    traceAdded += added;
    char line[160];
    sprintf_s(line, "echo(\"SKIFIX_TRACE extended %d added %d (this pass %d)\");", traceExtended, traceAdded, added);
    Evaluate(line);
#else
    (void)added;
#endif
}

// Called in place of "call [esi+0xd0]": eax = this, edx = &target.p, ecx = &imageList (Borland
// register convention; ebx, esi, edi and ebp must survive). Its result is not used (0x505af0).
__declspec(naked) void ImageListThunk()
{
    __asm {
        push ebx
        push esi
        push edi
        push ebp
        mov ebx, eax
        mov edi, ecx
        mov ebp, edx                        // &target.p
        mov esi, [eax]
        call dword ptr [esi + 0xd0]         // the native list from the tick's end
        cmp dword ptr [ebx], 0x60fd88       // players only
        jne done
        push edi
        push ebp
        push ebx
        call AddTickTriggers
        add esp, 12
    done:
        pop ebp
        pop edi
        pop esi
        pop ebx
        ret
    }
}

// stepPosition's collision response: mov ecx,[eax]; call [ecx+0xb8] (processCollision, eax = this,
// edx = &info); test al,al. Called in its place; ebp is still stepPosition's frame, whose
// target.p is at [ebp+0x38] (the getImageList call at 0x505ae7 passes the same address).
const DWORD ResponseCall = 0x505c3f;
const BYTE ResponseCallNative[10] = {0x8b, 0x08, 0xff, 0x91, 0xb8, 0x00, 0x00, 0x00, 0x84, 0xc0};

__declspec(naked) void ResponseThunk()
{
    __asm {
        push ebx
        mov ebx, eax
        call dword ptr [ecx + 0xb8]         // processCollision; al = a new pass follows
        test al, al
        jz done
        push eax
        lea ecx, [ebp + 0x38]
        push ecx
        push ebx
        call AfterResponse
        add esp, 8
        pop eax
    done:
        pop ebx
        ret
    }
}

// Flag warp: while an item moves, Item::serverProcess sends clients only its position, once a second
// (setMaskBits(PositionMask) every 1.0 s); velocity goes out only on a throw. Clients run their own
// copy in between. When the server's copy bounces differently (off a player the client sees
// elsewhere, after a lost packet), the client's copy flies on the wrong way for up to a second, then
// snaps back: 7-27 m in tests with 160 ms ping and 2% loss. Two changes, server-only:
//  1. After Item::processCollision, if the item's velocity changed by more than 3 m/s (a bounce or a
//     hit, not ground sliding), send position and velocity at once.
//  2. The once-a-second update also carries velocity (same frequency, so no extra corrections).
const DWORD ItemVtableProcessCollision = 0x61ae38; // Item vtable 0x61ad80 slot 0xb8
const DWORD ItemProcessCollision = 0x45199c;       // Item::processCollision (eax this, edx info)
const DWORD SetMaskBits = 0x50a3e8;                // NetObject::setMaskBits (eax this, edx mask)
const DWORD ItemUpdateMaskByte = 0x451730;         // mov edx, 8 before the once-a-second update
const BYTE ItemUpdateNative[11] = {0xd8, 0x05, 0xa0, 0xac, 0x61, 0x00, 0xba, 0x08, 0x00, 0x00, 0x00};
const BYTE ItemProcessCollisionNative[6] = {0x53, 0x56, 0x57, 0x55, 0x83, 0xc4};
const BYTE SetMaskBitsNative[6] = {0x53, 0x56, 0xf6, 0x40, 0x10, 0x01};
const BYTE PositionAndVelocity = 0x28;             // PositionMask 0x8 | VelocityMask 0x20
DWORD OriginalItemProcessCollision = ItemProcessCollision;
// Grenades and mines (Mine : Item) have their own vtable (0x61b270, slot 0xb8 = 0x4589ec), and
// Mine::processCollision ends with a direct call to Item::processCollision. The client's copies of
// them do not collide with players either (SkiFix140 clears that bit for every item), so that call
// goes through the same thunk: mov edx,[esp]; mov eax,edi; call 0x45199c.
const DWORD MineItemCall = 0x458bcd;
const BYTE MineItemCallNative[10] = {0x8b, 0x14, 0x24, 0x8b, 0xc7, 0xe8, 0xca, 0x8d, 0xff, 0xff};
const DWORD MineVtableProcessCollision = 0x61b328;
const DWORD MineProcessCollision = 0x4589ec;

extern "C" int __cdecl ItemBounced(const float* before, const BYTE* item)
{
    const float* after = (const float*)(item + 0x194);  // lVelocity
    float dx = after[0] - before[0], dy = after[1] - before[1], dz = after[2] - before[2];
    return dx * dx + dy * dy + dz * dz > 3.0f * 3.0f;
}

__declspec(naked) void ItemProcessCollisionThunk()
{
    __asm {
        push ebx
        push esi
        mov ebx, eax
        sub esp, 12
        mov ecx, [ebx + 0x194]              // lVelocity before the response
        mov [esp], ecx
        mov ecx, [ebx + 0x198]
        mov [esp + 4], ecx
        mov ecx, [ebx + 0x19c]
        mov [esp + 8], ecx
        call dword ptr [OriginalItemProcessCollision]  // eax = this, edx = info
        mov esi, eax                        // keep its result (al)
        push ebx
        lea ecx, [esp + 4]
        push ecx
        call ItemBounced
        add esp, 8
        test eax, eax
        jz done
        mov eax, ebx
        mov edx, 0x28
        mov ecx, 0x50a3e8
        call ecx                            // setMaskBits(this, PositionMask | VelocityMask)
    done:
        mov eax, esi
        add esp, 12
        pop esi
        pop ebx
        ret
    }
}

// Flag stuck on a wall: SimMovement::testRestCondition puts an object to rest when it is in
// contact and slow, and SimMovement::processSurface sets contact for any surface it moves into,
// walls included. A flag dropped against a wall (a player hovering or jetting there) froze in mid
// air, partly inside the wall. For items only, contact now needs a surface that can hold them up
// (normal z >= 0.2); a wall still blocks them, they just keep falling.
const DWORD ContactStore = 0x506f7c;   // processSurface: mov byte ptr [ebx+0x1f4], 1 (contact = true)
const BYTE ContactStoreNative[7] = {0xc6, 0x83, 0xf4, 0x01, 0x00, 0x00, 0x01};
const BYTE ContactNormalUse[9] = {0xd8, 0x4d, 0x0c, 0xd9, 0x5d, 0x0c, 0xd9, 0x45, 0xf4}; // at 0x506f96: normal at [ebp+0xc]
DWORD ContactResume = 0x506f83;
float MinSupportZ = 0.2f;

__declspec(naked) void ItemContactThunk()
{
    __asm {
        cmp dword ptr [ebx], 0x61ad80       // Item vtable
        jne set
        fld dword ptr [ebp + 0x14]          // surface normal z (world space)
        fcomp dword ptr [MinSupportZ]
        fnstsw ax
        sahf
        jb skip                             // too steep to hold an item: no contact
    set:
        mov byte ptr [ebx + 0x1f4], 1
    skip:
        jmp dword ptr [ContactResume]
    }
}

// Flag updates starve on a busy server: GameBase::getUpdatePriority scores each object's update
// per client (in view x1.0, distance x0.4, sideways speed x0.4, type x0.2 - items 0.25, players
// 0.75 - and +0.1 per packet already skipped), and each packet is filled from the top. A flag behind
// you or far away scores about 0.05-0.2 against over 1.0 for every player in view, so with full
// packets its drop and bounce updates wait until enough skips pile up. Moving items get +1.0, the
// same as being in view; at-rest items are unchanged. This orders updates, it does not add any.
// Grenades and mines (Mine vtable) get the same; they keep the stock rest rule (ItemContactThunk).
const DWORD ItemVtableUpdatePriority = 0x61addc; // Item vtable slot 23
const DWORD MineVtableUpdatePriority = 0x61b2cc; // Mine vtable 0x61b270 slot 23
const DWORD GameBaseUpdatePriority = 0x4488e8;   // eax this, edx camInfo, ecx mask, [esp+4] skips; ret 4
const BYTE GameBaseUpdatePriorityNative[8] = {0x55, 0x8b, 0xec, 0x83, 0xc4, 0xa0, 0x53, 0x56};
DWORD OriginalItemUpdatePriority = GameBaseUpdatePriority;
float MovingItemBoost = 1.0f;

__declspec(naked) void ItemUpdatePriorityThunk()
{
    __asm {
        push ebx
        mov ebx, eax
        push dword ptr [esp + 8]            // updateSkips
        call dword ptr [OriginalItemUpdatePriority]  // pops its argument; result in st0
        test dword ptr [ebx + 0x164], 0x80  // AtRest
        jnz done
        fadd dword ptr [MovingItemBoost]
    done:
        pop ebx
        ret 4
    }
}

// Client handshake: a 1.40 client with SkiFix140 sends remoteEval(2048, SkiFixHello) on connect, and
// this answer switches on its matching prediction. Defined only while this plugin is active.
//
// From v10 a client also sends its SkiFix version and game (140 for SkiFix140, 150 for the 1.50
// client), and the answer adds this server's version and game: remoteSkiFix(1, 10, 111). The first
// argument stays 1: SkiFix140 v7 and older switch on only for exactly 1, and the script engine drops
// arguments a function does not declare, so older clients and servers ignore the new ones. The
// server logs the client's version as a number (a client string could forge console log lines); a
// client without one logs as 0, which is SkiFix140 v7 or older.
const DWORD ConsolePointer = 0x6583c4;  // CMDConsole* (0x5f3c8c returns it)
const DWORD ConsoleEvaluate = 0x5f41a8; // eax = console, edx = text, ecx = echo, 2 stack args (ret 8)
const BYTE ConsoleEvaluateNative[8] = {0x55, 0x8b, 0xec, 0x53, 0x56, 0x57, 0x8b, 0xf2};
const char HelloDefinition[] =
    "function remoteSkiFixHello(%clientId, %version, %game) { %version = %version + 0; %game = %game + 0; "
    "if (%version < 1) echo(\"SkiFix: client \" @ %clientId @ \" has a SkiFix client without a version (SkiFix140 v7 or older)\"); "
    "else echo(\"SkiFix: client \" @ %clientId @ \" has a SkiFix client: game \" @ %game @ \", version \" @ %version); "
    "remoteEval(%clientId, SkiFix, 1, 10, 111); }";

__declspec(naked) void Evaluate(const char*)
{
    __asm {
        push ebx
        mov edx, [esp + 8]
        push 0
        push 0
        mov eax, dword ptr ds:[0x6583c4]
        xor ecx, ecx
        mov ebx, 0x5f41a8
        call ebx
        pop ebx
        ret
    }
}

bool InImage(DWORD at, DWORD size)
{
    BYTE* base = (BYTE*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    return (DWORD)base == 0x400000 && at >= 0x400000 && at + size <= 0x400000 + nt->OptionalHeader.SizeOfImage;
}

bool Same(DWORD at, const BYTE* bytes, DWORD size) { return InImage(at, size) && memcmp((void*)at, bytes, size) == 0; }

bool Verify()
{
    if (!Same(0x40f78e, PlayerVtableStore, sizeof PlayerVtableStore) || !InImage(PlayerVtable + 0xb8, 4) ||
        *(DWORD*)(PlayerVtable + 0xb8) != PlayerProcessCollision)
    {
        printf("SkiFix: Player vtable not where expected; not the stock 1.11 Tribes.exe.\n");
        return false;
    }
    for (const Site& site : Sites)
        if (!Same(site.at, ZeroVelocity, sizeof ZeroVelocity) ||
            !Same(site.at + sizeof ZeroVelocity, NextInstruction, sizeof NextInstruction))
        {
            printf("SkiFix: %s bytes differ at 0x%08lX; not the stock 1.11 Tribes.exe.\n", site.name, site.at);
            return false;
        }
    if (!Same(FallbackCall - 11, FallbackCallNative, sizeof FallbackCallNative))
    {
        printf("SkiFix: setRotation fallback call differs at 0x%08lX; not the stock 1.11 Tribes.exe.\n", FallbackCall);
        return false;
    }
    if (!Same(RetryCountStore, RetryCountNative, sizeof RetryCountNative))
    {
        printf("SkiFix: collisionRetryCount store differs at 0x%08lX; not the stock 1.11 Tribes.exe.\n", RetryCountStore);
        return false;
    }
    if (!Same(VehicleVtableStore, VehicleVtableStoreNative, sizeof VehicleVtableStoreNative) ||
        !Same(VehicleTypeStore, VehicleTypeStoreNative, sizeof VehicleTypeStoreNative))
    {
        printf("SkiFix: Vehicle constructor differs at 0x%08lX; not the stock 1.11 Tribes.exe.\n", VehicleTypeStore);
        return false;
    }
    if (!Same(ImageListCall - 6, ImageListCallNative, sizeof ImageListCallNative) ||
        !InImage(PlayerVtable + 0xd0, 4) || *(DWORD*)(PlayerVtable + 0xd0) != 0x506888 ||
        !InImage(PlayerVtable + 0xc8, 4) || *(DWORD*)(PlayerVtable + 0xc8) != 0x506a84 ||
        !Same(0x506aa0, BuildCollisionBoxTimeSlice, sizeof BuildCollisionBoxTimeSlice) ||
        !Same(ResponseCall - 2, ResponseCallNative, sizeof ResponseCallNative))
    {
        printf("SkiFix: getImageList call differs at 0x%08lX; not the stock 1.11 Tribes.exe.\n", ImageListCall);
        return false;
    }
    if (!Same(ItemUpdateMaskByte - 7, ItemUpdateNative, sizeof ItemUpdateNative) ||
        !Same(ItemProcessCollision, ItemProcessCollisionNative, sizeof ItemProcessCollisionNative) ||
        !InImage(ItemVtableProcessCollision, 4) || *(DWORD*)ItemVtableProcessCollision != ItemProcessCollision ||
        !Same(SetMaskBits, SetMaskBitsNative, sizeof SetMaskBitsNative) ||
        !Same(MineItemCall - 5, MineItemCallNative, sizeof MineItemCallNative) ||
        !InImage(MineVtableProcessCollision, 4) || *(DWORD*)MineVtableProcessCollision != MineProcessCollision)
    {
        printf("SkiFix: Item update code differs; not the stock 1.11 Tribes.exe.\n");
        return false;
    }
    if (!Same(ContactStore, ContactStoreNative, sizeof ContactStoreNative) ||
        !Same(0x506f96, ContactNormalUse, sizeof ContactNormalUse))
    {
        printf("SkiFix: processSurface differs at 0x%08lX; not the stock 1.11 Tribes.exe.\n", ContactStore);
        return false;
    }
    if (!Same(GameBaseUpdatePriority, GameBaseUpdatePriorityNative, sizeof GameBaseUpdatePriorityNative) ||
        !InImage(ItemVtableUpdatePriority, 4) || *(DWORD*)ItemVtableUpdatePriority != GameBaseUpdatePriority ||
        !InImage(MineVtableUpdatePriority, 4) || *(DWORD*)MineVtableUpdatePriority != GameBaseUpdatePriority)
    {
        printf("SkiFix: getUpdatePriority differs at 0x%08lX; not the stock 1.11 Tribes.exe.\n", GameBaseUpdatePriority);
        return false;
    }
    return true;
}

// Every write keeps the bytes it replaced, so a failed write puts back the ones before it: mem.dll
// unloads a plugin whose Activate fails, and nothing may be left pointing into it.
struct Saved { DWORD at; DWORD size; BYTE bytes[20]; };
Saved saved[16];
int savedCount = 0;

bool Write(DWORD at, const void* bytes, DWORD size)
{
    DWORD old;
    if (savedCount == _countof(saved) || size > sizeof saved[0].bytes ||
        !VirtualProtect((void*)at, size, PAGE_EXECUTE_READWRITE, &old))
    {
        printf("SkiFix: cannot write at 0x%08lX.\n", at);
        return false;
    }
    Saved& s = saved[savedCount++];
    s.at = at; s.size = size; memcpy(s.bytes, (void*)at, size);
    memcpy((void*)at, bytes, size);
    VirtualProtect((void*)at, size, old, &old);
    return true;
}

void Rollback()
{
    while (savedCount)
    {
        Saved& s = saved[--savedCount];
        DWORD old;
        if (VirtualProtect((void*)s.at, s.size, PAGE_EXECUTE_READWRITE, &old))
        {
            memcpy((void*)s.at, s.bytes, s.size);
            VirtualProtect((void*)s.at, s.size, old, &old);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
}

void PutDword(BYTE* p, DWORD value) { memcpy(p, &value, 4); }

// cmp dword ptr [ebx],PlayerVtable / je resume / three "mov dword ptr [ebx+off],0" / jmp resume
BYTE* BuildStub(BYTE* stub, DWORD resume)
{
    BYTE* p = stub;
    *p++ = 0x81; *p++ = 0x3b; PutDword(p, PlayerVtable); p += 4;
    *p++ = 0x74; *p++ = 30;                         // je over the three 10-byte stores
    for (DWORD offset = 0x194; offset <= 0x19c; offset += 4)
    {
        *p++ = 0xc7; *p++ = 0x83; PutDword(p, offset); p += 4; PutDword(p, 0); p += 4;
    }
    *p++ = 0xe9; PutDword(p, resume - (DWORD)(p + 4)); p += 4;
    return p;
}

bool Patch()
{
    BYTE* stubs = (BYTE*)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stubs) { printf("SkiFix: VirtualAlloc failed.\n"); return false; }
    BYTE* next = stubs;
    for (const Site& site : Sites)
    {
        BYTE* stub = next;
        next = BuildStub(stub, site.at + sizeof ZeroVelocity);
        BYTE code[sizeof ZeroVelocity];
        memset(code, 0x90, sizeof code);            // nop the rest of the zeroing block
        code[0] = 0xe9; PutDword(code + 1, (DWORD)stub - (site.at + 5));
        if (!Write(site.at, code, sizeof code)) return false;
    }
    BYTE fallback[5] = {0xe8, 0, 0, 0, 0};
    PutDword(fallback + 1, (DWORD)&FallbackThunk - (FallbackCall + 5));
    if (!Write(FallbackCall, fallback, sizeof fallback)) return false;
    if (!Write(RetryCountStore + 6, &RetryCount, 1)) return false;
    BYTE vehicle[7] = {0xe9, 0, 0, 0, 0, 0x90, 0x90};
    PutDword(vehicle + 1, (DWORD)&VehicleRetryThunk - (VehicleTypeStore + 5));
    if (!Write(VehicleTypeStore, vehicle, sizeof vehicle)) return false;
    BYTE call[6] = {0xe8, 0, 0, 0, 0, 0x90};
    PutDword(call + 1, (DWORD)&ImageListThunk - (ImageListCall + 5));
    if (!Write(ImageListCall, call, sizeof call)) return false;
    BYTE response[6] = {0xe8, 0, 0, 0, 0, 0x90};
    PutDword(response + 1, (DWORD)&ResponseThunk - (ResponseCall + 5));
    if (!Write(ResponseCall, response, sizeof response)) return false;
    DWORD thunk = (DWORD)&ItemProcessCollisionThunk;
    if (!Write(ItemUpdateMaskByte, &PositionAndVelocity, 1) || !Write(ItemVtableProcessCollision, &thunk, 4)) return false;
    BYTE mine[5] = {0xe8, 0, 0, 0, 0};
    PutDword(mine + 1, thunk - (MineItemCall + 5));
    if (!Write(MineItemCall, mine, sizeof mine)) return false;
    BYTE jump[7] = {0xe9, 0, 0, 0, 0, 0x90, 0x90};
    PutDword(jump + 1, (DWORD)&ItemContactThunk - (ContactStore + 5));
    if (!Write(ContactStore, jump, sizeof jump)) return false;
    DWORD priority = (DWORD)&ItemUpdatePriorityThunk;
    if (!Write(ItemVtableUpdatePriority, &priority, 4) || !Write(MineVtableUpdatePriority, &priority, 4)) return false;
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    return true;
}

// mem.dll's plugin object: vtable[0] is a thiscall bool activate(); [+8] must be the double 4.0;
// [+0x10]/[+0x14] the name; [+0x1c] bit 1 = load on a server (as Extras and DoSFix).
class SkiFixPlugin
{
public:
    virtual bool Activate()
    {
        if (!Verify()) return false;
        if (!Patch())
        {
            Rollback();
            return false;
        }
        printf("SkiFix loaded: 8 collision passes per tick; players keep their speed if a tick runs out "
               "and touch triggers along the whole tick.\n");
        if (Same(ConsoleEvaluate, ConsoleEvaluateNative, sizeof ConsoleEvaluateNative) && InImage(ConsolePointer, 4) &&
            *(DWORD*)ConsolePointer)
        {
            Evaluate(HelloDefinition);
            announce = true;
        }
        else
            printf("SkiFix: console not ready; SkiFix140 clients will not be told to match.\n");
        return true;
    }
    virtual ~SkiFixPlugin() {}

    double interfaceVersion = 4.0; // MSVC pads the vtable pointer to 8 for this double
    const char* name = "SkiFix";
    const char* name2 = "SkiFix";
    const char* version = "10";
    int flags = 1;
    bool active = false;
};

static_assert(sizeof(void*) == 4, "Build SkiFix as 32-bit.");
static_assert(offsetof(SkiFixPlugin, interfaceVersion) == 8 && offsetof(SkiFixPlugin, name) == 0x10 &&
              offsetof(SkiFixPlugin, flags) == 0x1c, "mem.dll plugin layout");

SkiFixPlugin* plugin;

} // namespace

extern "C" __declspec(dllexport) SkiFixPlugin* getPlugin()
{
    if (!plugin) plugin = new SkiFixPlugin;
    return plugin;
}
