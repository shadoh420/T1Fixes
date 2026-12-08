// SkiFix140: client-side match for the SkiFix server plugin (Tribes 1.11 server), for the 1.40
// retail client. Drop SkiFix140.dll into plugins\ (rasadhlp autoPluginLoader).
//
// The server plugin keeps a player's velocity when SimMovement runs out of collision retries (the
// "ski bug" dead stop) and allows 8 retries instead of 3. When active, this plugin runs the same 8
// stepPosition passes without 1.40's escape pass. Without this plugin the 1.40 client still
// predicts the stop and is corrected a moment later. With it, the client predicts what the SkiFix
// server does.
//
// Everything is gated by $SkiFix::active, which is 0 on every new connection. A SkiFix server
// answers the client's SkiFixHello with remoteSkiFix(1); on any other server the client behaves
// exactly like stock 1.40. If the client exe is not the expected 1.40 build, nothing is patched.
#include <windows.h>
#include <stdio.h>

static int g_active = 0;  // $SkiFix::active
static int g_kept = 0;    // $SkiFix::keptStops: player exhaustions predicted with velocity kept
static int g_zeroed = 0;  // $SkiFix::zeroedStops: player exhaustions predicted as a dead stop
#ifdef SKIFIX_TRACE
static int g_vehicleSteps = 0;  // test builds: $SkiFix::vehicleSteps, active stepPosition calls left stock for a vehicle
#endif

// Player vtable 0x65cea4 (RTTI .?AVPlayer@@ -> locator 0x6a0d78 -> vtable), used in the stop stubs.
// Console object at 0x6e284c; addVariable 0x403560 is thiscall (id, name, type, address) and
// evaluate 0x403aa0 is thiscall (text, echo, file, privilege); both ret 0x10.
static const DWORD ConsoleObject = 0x6e284c;
static const int ConsoleInt = 2;

// From v8 the hello carries this plugin's version and game (8, 140), and a SkiFix v10 server answers
// remoteSkiFix(1, <its version>, <its game: 111, or 150 for a 1.50 host>). The script engine drops
// arguments a function does not declare, so older servers ignore ours, and a server without a
// version leaves $SkiFix::serverVersion at 0 (SkiFix v9 or older). Prediction still follows only
// the first argument; nothing reads the version yet.
static const char AcceptedEval[] =
    "$SkiFix::active = 0; $SkiFix::serverVersion = 0; $SkiFix::serverGame = 0; "
    "remoteEval(2048, SkiFixHello, 8, 140); onConnection(Accepted);";
static const char RemoteDefinition[] =
    "function remoteSkiFix(%server, %on, %version, %game) { if (%server != 2048) return; $SkiFix::active = (%on == 1); "
    "$SkiFix::serverVersion = %version + 0; $SkiFix::serverGame = %game + 0; "
    "echo(\"SkiFix140: server runs SkiFix (version \" @ $SkiFix::serverVersion @ \", game \" @ $SkiFix::serverGame @ "
    "\"), prediction matched: \" @ $SkiFix::active); }";

// Resume addresses for the stubs (jmp dword ptr [x]).
static DWORD SetPositionRetryResume = 0x52fcf4;   // the jl after the retry compare
static DWORD StepRetryResume = 0x5301ff;
static DWORD SetPositionStopResume = 0x52fd2d;    // mov byte ptr [ebp+0x1e5], 1
static DWORD StepStopResume = 0x53025a;

// Vehicles (type VehicleObjectType 1 << 29 at +0x50, set by the Vehicle constructor 0x4e59fd) keep
// the stock passes and escape pass, as the SkiFix server keeps their stock 3 passes.

// SimMovement::setPosition retry loop: cmp esi, [ebp+0x204] -> count is max(count, 8) when active.
__declspec(naked) static void SetPositionRetry() {
    __asm {
        push eax
        mov eax, dword ptr [ebp + 0x204]
        cmp dword ptr [g_active], 0
        je compare
        test dword ptr [ebp + 0x50], 0x20000000
        jnz compare
        cmp eax, 8
        jge compare
        mov eax, 8
    compare:
        cmp esi, eax
        pop eax
        jmp dword ptr [SetPositionRetryResume]
    }
}

// SimMovement::stepPosition retry loop: mov ecx, [ebp+0x204]. The 1.40 loop runs while
// passes < ecx + 1 (count passes plus the escape pass), so when active ecx = max(count, 8) - 1:
// 8 passes, as on the 1.11 SkiFix server.
__declspec(naked) static void StepRetry() {
    __asm {
        mov ecx, dword ptr [ebp + 0x204]
        cmp dword ptr [g_active], 0
        je done
        test dword ptr [ebp + 0x50], 0x20000000
#ifdef SKIFIX_TRACE
        jz player
        inc dword ptr [g_vehicleSteps]
        jmp done
    player:
#else
        jnz done
#endif
        cmp ecx, 8
        jge less
        mov ecx, 8
    less:
        dec ecx
    done:
        jmp dword ptr [StepRetryResume]
    }
}

// stepPosition escape pass: cmp eax, [ebp+0x204] / jne. On the pass equal to the stored count,
// 1.40 adds |v|/50 to the z of the velocity it uses for that pass's target (target = p + v' * the
// time left). The 1.11 server has no such pass, so skip it when active.
static DWORD EscapeResume = 0x52fefd;
static DWORD EscapeSkip = 0x52ffda;
__declspec(naked) static void StepEscape() {
    __asm {
        cmp dword ptr [g_active], 0
        je stock
        test dword ptr [ebp + 0x50], 0x20000000
        jz skip
    stock:
        cmp eax, dword ptr [ebp + 0x204]
        jne skip
        jmp dword ptr [EscapeResume]
    skip:
        jmp dword ptr [EscapeSkip]
    }
}

// Player::updateMove: if (!stepPosition(tmat)) setRotation(&tmat, true) at 0x4bb34f. Stock has zeroed
// lVelocity by then; with the velocity kept, setPosition's collision response could move the player
// one tick ahead untested, or (stepSurface, collisionTime 1.0) to step - 0.968 * v. When active, run
// the fallback with lVelocity zero, as the SkiFix server does, then restore it.
static DWORD SetRotationTarget = 0x5305b0;
static DWORD FallbackReturn, FallbackThis, FallbackVelocity[3];
__declspec(naked) static void FallbackThunk() {
    __asm {
        cmp dword ptr [g_active], 0
        je stock
        mov dword ptr [FallbackThis], ecx
        mov eax, dword ptr [ecx + 0x1a8]
        mov dword ptr [FallbackVelocity], eax
        mov eax, dword ptr [ecx + 0x1ac]
        mov dword ptr [FallbackVelocity + 4], eax
        mov eax, dword ptr [ecx + 0x1b0]
        mov dword ptr [FallbackVelocity + 8], eax
        xor eax, eax
        mov dword ptr [ecx + 0x1a8], eax
        mov dword ptr [ecx + 0x1ac], eax
        mov dword ptr [ecx + 0x1b0], eax
        pop dword ptr [FallbackReturn]      // the two arguments stay for setRotation (ret 8)
        call dword ptr [SetRotationTarget]
        mov ecx, dword ptr [FallbackThis]
        mov edx, dword ptr [FallbackVelocity]
        mov dword ptr [ecx + 0x1a8], edx
        mov edx, dword ptr [FallbackVelocity + 4]
        mov dword ptr [ecx + 0x1ac], edx
        mov edx, dword ptr [FallbackVelocity + 8]
        mov dword ptr [ecx + 0x1b0], edx
        jmp dword ptr [FallbackReturn]      // al = setRotation's result
    stock:
        jmp dword ptr [SetRotationTarget]
    }
}

// setPosition exhaustion: st0 = 0. A Player keeps lVelocity when active; aVelocity is zeroed as before.
__declspec(naked) static void SetPositionStop() {
    __asm {
        cmp dword ptr [ebp], 0x65cea4
        jne zero
        cmp dword ptr [g_active], 0
        je zeroPlayer
        inc dword ptr [g_kept]
        jmp keep
    zeroPlayer:
        inc dword ptr [g_zeroed]
    zero:
        fst dword ptr [ebp + 0x1a8]
        fst dword ptr [ebp + 0x1ac]
        fst dword ptr [ebp + 0x1b0]
    keep:
        lea ecx, [esp + 0x10]
        push ecx
        fst dword ptr [ebp + 0x1cc]
        mov ecx, ebp
        fst dword ptr [ebp + 0x1d0]
        fstp dword ptr [ebp + 0x1d4]
        jmp dword ptr [SetPositionStopResume]
    }
}

// stepPosition exhaustion, same rule.
__declspec(naked) static void StepStop() {
    __asm {
        cmp dword ptr [ebp], 0x65cea4
        jne zero
        cmp dword ptr [g_active], 0
        je zeroPlayer
        inc dword ptr [g_kept]
        jmp keep
    zeroPlayer:
        inc dword ptr [g_zeroed]
    zero:
        fst dword ptr [ebp + 0x1a8]
        fst dword ptr [ebp + 0x1ac]
        fst dword ptr [ebp + 0x1b0]
    keep:
        lea ecx, [esp + 0x2c]
        push ecx
        mov ecx, ebp
        fst dword ptr [ebp + 0x1cc]
        fst dword ptr [ebp + 0x1d0]
        fstp dword ptr [ebp + 0x1d4]
        jmp dword ptr [StepStopResume]
    }
}

// With a SkiFix server, the client's copy of a flag, item, grenade or mine no longer collides with
// players: a player is never in exactly the same place on the client as on the server, so the
// copies split and the client's flag warped back up to a second later. A SkiFix server sends the
// real bounce at once (for grenades and mines from server v8). The change is made where the copy
// builds its collision list, SimMovement::getImageList (0x52f7a0, vtable slot 0xd0 of Item and
// Mine): mov ecx, [ebx+0x200] (collisionMask). A ghost (netFlags +0x54 bit 1) of type Item
// (1 << 21) or Mine (1 << 26) loses SimPlayerObjectType (1 << 7) from its stored mask, so copies
// that arrived before the server's answer are covered too. (v5 and earlier changed only new copies.)
static DWORD ItemMaskResume = 0x52f7bb;
__declspec(naked) static void ItemClientMask() {
    __asm {
        cmp dword ptr [g_active], 0
        je load
        test byte ptr [ebx + 0x54], 2
        jz load
        test dword ptr [ebx + 0x50], 0x04200000
        jz load
        and dword ptr [ebx + 0x200], 0xffffff7f
    load:
        mov ecx, dword ptr [ebx + 0x200]
        jmp dword ptr [ItemMaskResume]
    }
}

// SimMovement::processSurface: mov byte ptr [esi+0x208], 1 (contact = true). The rest test treats
// "in contact and slow" as at rest, so a flag dropped against a wall froze in mid air. With a
// SkiFix server (which does the same), an item's contact needs a surface that can hold it up:
// normal z >= 0.2, compared on the float's bits (positive floats order like ints) to leave the
// FPU stack alone. Item vtable only: grenades and mines keep the stock rule, as on the server.
static DWORD ContactResume = 0x52e18a;
__declspec(naked) static void ItemContact() {
    __asm {
        cmp dword ptr [g_active], 0
        je set
        cmp dword ptr [esi], 0x65addc       // Item vtable (RTTI .?AVItem@@, locator 0x69fcfc)
        jne set
        cmp dword ptr [esp + 0x20], 0x3e4ccccd  // surface normal z against 0.2f
        jl skip
    set:
        mov byte ptr [esi + 0x208], 1
    skip:
        jmp dword ptr [ContactResume]
    }
}

__declspec(naked) static void AddVariable(const char*, int, void*) {
    __asm {
        push dword ptr [esp + 0x0c]
        push dword ptr [esp + 0x0c]
        push dword ptr [esp + 0x0c]
        push 0
        mov ecx, dword ptr ds:[0x6e284c]
        mov eax, 0x403560
        call eax
        ret
    }
}

__declspec(naked) static void Evaluate(const char*) {
    __asm {
        push 0
        push 0
        push 0
        push dword ptr [esp + 0x10]
        mov ecx, dword ptr ds:[0x6e284c]
        mov eax, 0x403aa0
        call eax
        ret
    }
}

struct Check { DWORD va; const char* bytes; int length; };
// The console calls first: Verify() echoes a mismatch only when all of these matched.
static const int ConsoleChecks = 4;
static const Check Expected[] = {
    {0x403560, "\x8b\x44\x24\x10\x8b\x4c\x24\x0c", 8},            // addVariable
    {0x403aa0, "\x64\xa1\x00\x00\x00\x00\x6a\xff", 8},            // evaluate
    {0x442b9b, "\x68\xb0\xbf\x64\x00\xe8", 6},                    // push "onConnection(Accepted);"
    {0x44356d, "\x68\xb0\xbf\x64\x00\xe8", 6},
    {0x52eb7c, "\xc7\x86\x04\x02\x00\x00", 6},                    // SimMovement() retry count store
    {0x52fcee, "\x3b\xb5\x04\x02\x00\x00\x7c\xa9", 8},            // setPosition retry compare
    {0x5301f9, "\x8b\x8d\x04\x02\x00\x00\xd9\x5c\x24\x14", 10},   // stepPosition retry load
    {0x52fef1, "\x3b\x85\x04\x02\x00\x00\x0f\x85\xdd\x00\x00\x00\x8b\x4c\x24\x40", 16}, // escape-pass test, EscapeResume
    {0x52ffda, "\x8b\x7c\x24\x44", 4},                            // EscapeSkip
    {0x4bb346, "\x6a\x01\x8d\x44\x24\x64\x50\x8b\xcd\xe8\x5c\x52\x07\x00", 14}, // updateMove: call setRotation
    {0x5305b0, "\x83\xec\x34\x56", 4},                            // setRotation
    // setPosition exhaustion, all of the replaced range and the resume instruction
    {0x52fcf8, "\x81\x8d\x78\x01\x00\x00\x80\x00\x00\x00\xd9\x95\xa8\x01\x00\x00\xd9\x95\xac\x01\x00\x00"
               "\x8d\x4c\x24\x10\xd9\x95\xb0\x01\x00\x00\x51\xd9\x95\xcc\x01\x00\x00\x8b\xcd\xd9\x95\xd0"
               "\x01\x00\x00\xd9\x9d\xd4\x01\x00\x00\xc6\x85\xe5\x01\x00\x00\x01", 60},
    // stepPosition exhaustion, the same
    {0x530215, "\x81\x8d\x78\x01\x00\x00\x80\x00\x00\x00\x8d\x85\xa0\x00\x00\x00\x50\x8b\xcd\xe8\x13\xd9"
               "\xff\xff\xd9\xee\xd9\x95\xa8\x01\x00\x00\x8d\x4c\x24\x2c\xd9\x95\xac\x01\x00\x00\x51\xd9"
               "\x95\xb0\x01\x00\x00\x8b\xcd\xd9\x95\xcc\x01\x00\x00\xd9\x95\xd0\x01\x00\x00\xd9\x9d\xd4"
               "\x01\x00\x00\xc6\x85\xe5\x01\x00\x00\x01", 76},
    {0x65cea0, "\x78\x0d\x6a\x00", 4},                            // Player vtable[-1] = locator
    {0x52f7a0, "\x83\xec\x5c\x53\x8b\xd9", 6},                    // SimMovement::getImageList, ebx = this
    {0x52f7b5, "\x8b\x8b\x00\x02\x00\x00\x89\x44\x24\x0c", 10},   // ... mov ecx, [ebx+0x200] (collisionMask)
    {0x65aeac, "\xa0\xf7\x52\x00", 4},                            // Item vtable slot 0xd0 = getImageList
    {0x65b314, "\xa0\xf7\x52\x00", 4},                            // Mine vtable slot 0xd0 = getImageList
    {0x49e3cc, "\x8b\x56\x54", 3},                                // Item::initResources: netFlags at +0x54,
    {0x49e3d2, "\xd1\xea\xf6\xc2\x01", 5},                        // ... IsGhost = bit 1
    {0x49df78, "\xc7\x46\x50\x00\x00\x20\x00", 7},                // Item constructor: type = 1 << 21
    {0x4a061e, "\xc7\x46\x50\x00\x00\x00\x04", 7},                // Mine constructor: type = 1 << 26
    {0x4e59fd, "\xc7\x46\x50\x00\x00\x00\x20", 7},                // Vehicle constructor: type = 1 << 29
    {0x52e156, "\xd9\x86\xb0\x01\x00\x00\xd9\x44\x24\x20", 10},   // processSurface: normal z at [esp+0x20]
    {0x52e183, "\xc6\x86\x08\x02\x00\x00\x01", 7},                // ... contact = true
    {0x65add8, "\xfc\xfc\x69\x00", 4},                            // Item vtable[-1] = locator
};

// Only addresses inside this exe, loaded at its fixed base, are read: the DLL can be loaded by any
// program in the folder that looks up a host name.
static bool InImage(DWORD va, DWORD size) {
    BYTE* base = (BYTE*)GetModuleHandleA(NULL);
    if ((DWORD)base != 0x400000) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    return va >= 0x400000 && va + size <= 0x400000 + nt->OptionalHeader.SizeOfImage;
}

static bool Same(const Check& c) {
    return InImage(c.va, c.length) && memcmp((const void*)c.va, c.bytes, c.length) == 0;
}

static bool ConsoleReady() {
    return InImage(ConsoleObject, 4) && *(DWORD*)ConsoleObject;
}

static bool Verify() {
    for (int i = 0; i < _countof(Expected); i++)
        if (!Same(Expected[i])) {
            char line[160];
            sprintf_s(line, "echo(\"SkiFix140: unexpected bytes at %08lx, not the 1.40 retail client; nothing patched\");",
                      Expected[i].va);
            bool console = i >= ConsoleChecks && ConsoleReady();
            for (int j = 0; j < ConsoleChecks && console; j++) console = Same(Expected[j]);
            if (console)
                Evaluate(line);
            else
                OutputDebugStringA(line);
            return false;
        }
    return InImage(ConsoleObject, 4);
}

// Every write keeps the bytes it replaced, so a failed write puts back the ones before it.
struct Saved { DWORD va; int length; BYTE bytes[64]; };
static Saved saved[16];
static int savedCount = 0;

static bool Write(DWORD va, const void* bytes, int length) {
    DWORD old;
    if (savedCount == _countof(saved) || length > (int)sizeof saved[0].bytes ||
        !VirtualProtect((void*)va, length, PAGE_EXECUTE_READWRITE, &old))
        return false;
    Saved& s = saved[savedCount++];
    s.va = va; s.length = length; memcpy(s.bytes, (void*)va, length);
    memcpy((void*)va, bytes, length);
    VirtualProtect((void*)va, length, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)va, length);
    return true;
}

static void Rollback() {
    while (savedCount) {
        Saved& s = saved[--savedCount];
        DWORD old;
        if (VirtualProtect((void*)s.va, s.length, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy((void*)s.va, s.bytes, s.length);
            VirtualProtect((void*)s.va, s.length, old, &old);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
}

// jmp target, then NOPs to the end of the replaced range.
static bool Jump(DWORD va, int length, void* target) {
    BYTE code[64];
    code[0] = 0xe9;
    *(DWORD*)(code + 1) = (DWORD)target - (va + 5);
    memset(code + 5, 0x90, length - 5);
    return Write(va, code, length);
}

static bool Patch() {
    BYTE call[5] = {0xe8};
    *(DWORD*)(call + 1) = (DWORD)&FallbackThunk - (0x4bb34f + 5);
    DWORD text = (DWORD)AcceptedEval;
    if (!Jump(0x52fcee, 6, SetPositionRetry) || !Jump(0x5301f9, 6, StepRetry) || !Jump(0x52fef1, 12, StepEscape) ||
        !Write(0x4bb34f, call, 5) || !Jump(0x52fd02, 0x52fd2d - 0x52fd02, SetPositionStop) ||
        !Jump(0x53022f, 0x53025a - 0x53022f, StepStop) || !Jump(0x52f7b5, 6, ItemClientMask) ||
        !Jump(0x52e183, 7, ItemContact) ||
        !Write(0x442b9c, &text, 4) || !Write(0x44356e, &text, 4)) {
        Rollback();
        return false;
    }
    AddVariable("SkiFix::active", ConsoleInt, &g_active);
    AddVariable("SkiFix::keptStops", ConsoleInt, &g_kept);
    AddVariable("SkiFix::zeroedStops", ConsoleInt, &g_zeroed);
#ifdef SKIFIX_TRACE
    AddVariable("SkiFix::vehicleSteps", ConsoleInt, &g_vehicleSteps);
#endif
    Evaluate(RemoteDefinition);
    return true;
}

// The checks, the code changes and the console calls are made on the game thread, at the first
// frame (the first call to SwapBuffers), as in HiResHud. The plugin loader runs DllMain on a
// different thread while the game runs. Up to v6, DllMain called the console from that thread:
// with a -host start, this crashed the game while it compiled the mission scripts.
static void Install() {
    if (Verify() && ConsoleReady())
        Evaluate(Patch() ? "echo(\"SkiFix140 v8 loaded (off until a SkiFix server enables it)\");"
                         : "echo(\"SkiFix140: a patch write failed; nothing patched\");");
}

typedef BOOL(WINAPI* SwapBuffersFn)(HDC);
static SwapBuffersFn realSwapBuffers;
static bool installed = false;

static BOOL WINAPI HookSwapBuffers(HDC dc) {
    if (!installed) {
        installed = true;
        Install();
    }
    return realSwapBuffers(dc);
}

// Replace gdi32 SwapBuffers in the import table of Tribes.exe (as HiResHud and HudKit do). This
// is one pointer write, thus safe while the game thread runs. The hook stays: another plugin can
// replace the same entry after this one.
static bool HookImport() {
    char* base = (char*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return false;
    for (IMAGE_IMPORT_DESCRIPTOR* imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); imp->Name; imp++) {
        if (_stricmp(base + imp->Name, "gdi32.dll") || !imp->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA* names = (IMAGE_THUNK_DATA*)(base + imp->OriginalFirstThunk);
        IMAGE_THUNK_DATA* addrs = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            IMAGE_IMPORT_BY_NAME* byName = (IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData);
            if (strcmp((const char*)byName->Name, "SwapBuffers")) continue;
            DWORD old;
            if (!VirtualProtect(&addrs->u1.Function, sizeof addrs->u1.Function, PAGE_READWRITE, &old))
                return false;
            realSwapBuffers = (SwapBuffersFn)addrs->u1.Function;
            addrs->u1.Function = (ULONG_PTR)HookSwapBuffers;
            VirtualProtect(&addrs->u1.Function, sizeof addrs->u1.Function, old, &old);
            return true;
        }
    }
    return false;
}

// Here only the console code is checked (Install does all the checks). No console call here.
BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        bool console = true;
        for (int i = 0; i < ConsoleChecks && console; i++) console = Same(Expected[i]);
        if (!console || !HookImport())
            OutputDebugStringA("SkiFix140: not the 1.40 retail client; nothing patched\n");
    }
    return TRUE;
}
