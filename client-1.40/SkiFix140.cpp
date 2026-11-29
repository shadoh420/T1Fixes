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

// Player vtable 0x65cea4 (RTTI .?AVPlayer@@ -> locator 0x6a0d78 -> vtable), used in the stop stubs.
// Console object at 0x6e284c; addVariable 0x403560 is thiscall (id, name, type, address) and
// evaluate 0x403aa0 is thiscall (text, echo, file, privilege); both ret 0x10.
static const DWORD ConsoleObject = 0x6e284c;
static const int ConsoleInt = 2;

static const char AcceptedEval[] =
    "$SkiFix::active = 0; remoteEval(2048, SkiFixHello); onConnection(Accepted);";
static const char RemoteDefinition[] =
    "function remoteSkiFix(%server, %on) { if (%server != 2048) return; $SkiFix::active = (%on == 1); "
    "echo(\"SkiFix140: server runs SkiFix, prediction matched: \" @ $SkiFix::active); }";

// Resume addresses for the stubs (jmp dword ptr [x]).
static DWORD SetPositionRetryResume = 0x52fcf4;   // the jl after the retry compare
static DWORD StepRetryResume = 0x5301ff;
static DWORD SetPositionStopResume = 0x52fd2d;    // mov byte ptr [ebp+0x1e5], 1
static DWORD StepStopResume = 0x53025a;

// SimMovement::setPosition retry loop: cmp esi, [ebp+0x204] -> count is max(count, 8) when active.
__declspec(naked) static void SetPositionRetry() {
    __asm {
        push eax
        mov eax, dword ptr [ebp + 0x204]
        cmp dword ptr [g_active], 0
        je compare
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
        jne skip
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

// Item::initResources, ghost branch: mov eax, [0x6d1978] (the client item collision mask). With a
// SkiFix server, the client's copy of a flag or item (grenades and mines too: Mine::initResources
// calls this) no longer collides with players: a player is never in exactly the same place on the
// client as on the server, so the copies split and the client's flag warped back up to a second
// later. A SkiFix server sends the real bounce at once (for grenades and mines from server v8).
// Only ghosts created after the server's answer get the mask; earlier ones keep stock collision.
static DWORD ItemMaskResume = 0x49e3f5;
__declspec(naked) static void ItemClientMask() {
    __asm {
        mov eax, dword ptr ds:[0x6d1978]
        cmp dword ptr [g_active], 0
        je done
        and eax, 0xffffff7f                 // clear SimPlayerObjectType (1 << 7)
    done:
        jmp dword ptr [ItemMaskResume]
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
    {0x49e3f0, "\xa1\x78\x19\x6d\x00\x89\x86\x00\x02\x00\x00", 11}, // Item ghost collision mask
    {0x6d1978, "\x86\x00\xc0\x20", 4},                            // ... = 0x20c00086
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
        !Jump(0x53022f, 0x53025a - 0x53022f, StepStop) || !Jump(0x49e3f0, 5, ItemClientMask) ||
        !Write(0x442b9c, &text, 4) || !Write(0x44356e, &text, 4)) {
        Rollback();
        return false;
    }
    AddVariable("SkiFix::active", ConsoleInt, &g_active);
    AddVariable("SkiFix::keptStops", ConsoleInt, &g_kept);
    AddVariable("SkiFix::zeroedStops", ConsoleInt, &g_zeroed);
    Evaluate(RemoteDefinition);
    return true;
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH && Verify() && ConsoleReady())
        Evaluate(Patch() ? "echo(\"SkiFix140 v5 loaded (off until a SkiFix server enables it)\");"
                         : "echo(\"SkiFix140: a patch write failed; nothing patched\");");
    return TRUE;
}
