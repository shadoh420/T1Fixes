// AimLag: Tribes 1.11 server plugin for mem.dll's PluginLoader (stock 1.11 Tribes.exe).
//
// A stock server fires a human player's shot along the aim the player had two moves (64 ms) earlier.
// Player::serverUpdateMove (0x413f18) acts on the trigger edge of move N while move N-1 still waits in
// lastPlayerMove, and updateMove (0x415304) ticks the weapons before it applies that move's turn. So at
// the moment a round spawns, the turns of moves N-1 and N are not applied yet. A flick that ends on the
// fire key sends the round down the old aim. Held weapons (chaingun) fire from that same weapon tick and
// lag the same way. Bots copy their move in first and are one move behind; they are left alone.
//
// The fix is the one the 1.50 rebuild uses: on the trigger edge, and around the slot-0 weapon tick while
// the trigger is held, advance the player's yaw, pitch and object matrix by the queued turns, let the
// weapon fire, then put back every value exactly. Movement, the ghost updates and the client see stock
// values; only the round's direction changes. Only the server changes: stock clients need nothing.
//   - Eye-aimed weapons (accuFire: disc, blaster, plasma, laser) aim off the eye transform, which is built
//     from viewPitch and the object matrix, so they get the full yaw and pitch correction.
//   - Muzzle-aimed weapons (chaingun, grenade launcher, mortar) take yaw from the object matrix, so they get
//     the yaw correction. Their pitch comes from the animated arm node unless $pref::aimFromView is on.
//   - The matrix is rebuilt from the advanced yaw: the rotation alone would only store the value, and the
//     round's direction comes from the matrix. Before each advance the plugin rebuilds the matrix from the
//     current yaw and compares; if they differ (a passenger riding a vehicle, say), it leaves that shot stock.
//
// Prefs (read at most once a second):
//   $pref::aimLagFix = 0;    stock aim (default 1)
//   $pref::aimFromView = 1;  human muzzle-aimed weapons pitch with the view, as bots' and eye-aimed weapons
//                            already do, instead of with the animated arm (default 0; this changes where
//                            chaingun, grenade launcher and mortar rounds go, so it is opt-in)
//   $pref::aimLagDiag = 1;   echo each correction: "[AIMLAG] client <id> fix|burst corrected=<deg>
//                            (queued yaw=<deg> pitch=<deg>)", plus how many shots were left stock
//
// Not with ForcePlayerSim.dll (it defers every shot until after updateMove): AimLag declines to load if
// fireImageProjectile or updateMove has been hooked at its entry, and leaves shots stock if that happens later.
//
// Install: copy AimLag.dll to plugins\ and add  $PluginLoader::AimLag = True;  to
// plugins\scripts\PluginLoader.cs. Every byte it relies on is checked first; on any mismatch it changes
// nothing and declines to load. Build: build.cmd (32-bit, static CRT).

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace {

// ---- native code this relies on -----------------------------------------------------------------

struct Check { DWORD at; DWORD size; BYTE bytes[26]; const char* name; };

const Check Checks[] = {
    // serverUpdateMove trigger-down edge: lastPlayerMove.trigger [ebx+0x1003] off, moves->trigger [esi+0x13]
    // on: xor edx,edx; mov eax,ebx; call setImageTriggerDown (0x41a8f8)
    {0x413fa2, 26, {0x8a, 0x93, 0x03, 0x10, 0x00, 0x00, 0x84, 0xd2, 0x75, 0x10, 0x8a, 0x4e, 0x13, 0x84, 0xc9,
                    0x74, 0x09, 0x33, 0xd2, 0x8b, 0xc3, 0xe8, 0x3c, 0x69, 0x00, 0x00}, "trigger-down edge"},
    // lea edx,[ebx+0xff0] (lastPlayerMove); mov cl,1; mov eax,ebx; call updateMove (0x415304)
    {0x413fe6, 15, {0x8d, 0x93, 0xf0, 0x0f, 0x00, 0x00, 0xb1, 0x01, 0x8b, 0xc3, 0xe8, 0x0f, 0x13, 0x00, 0x00},
     "serverUpdateMove updateMove call"},
    // AI same-tick branch: mov cl,[ebx+0x101b]
    {0x413fbc, 6, {0x8a, 0x8b, 0x1b, 0x10, 0x00, 0x00}, "serverUpdateMove AI branch"},
    // updateMove's weapon loop: push 0.032f; mov edx,edi; mov eax,ebx; call updateImageState (0x41af68)
    {0x415316, 14, {0x68, 0x6f, 0x12, 0x03, 0x3d, 0x8b, 0xd7, 0x8b, 0xc3, 0xe8, 0x44, 0x5c, 0x00, 0x00},
     "updateMove weapon loop"},
    // ...then the turn: fld [esi+0x18] (turnRot); fadd rot.z; and viewPitch [ebx+0xfc4] += [esi+0x1c]
    {0x415bc6, 3, {0xd9, 0x46, 0x18}, "updateMove turn"},
    {0x415c49, 9, {0xd9, 0x46, 0x1c, 0xd8, 0x83, 0xc4, 0x0f, 0x00, 0x00}, "updateMove viewPitch"},
    // the pitch clamp's stored values, +-1.5359 rad
    {0x415c69, 10, {0xc7, 0x83, 0xc4, 0x0f, 0x00, 0x00, 0x09, 0x98, 0xc4, 0x3f}, "viewPitch clamp"},
    // setRot (0x44c8a4): rot at +0x244
    {0x44c8a4, 12, {0x8b, 0x0a, 0x89, 0x88, 0x44, 0x02, 0x00, 0x00, 0x8b, 0x4a, 0x04, 0x89}, "setRot"},
    // getEyeTransform (0x41248c): EulerF(viewPitch) at the eye node, times the object matrix [ebx+0x94]
    {0x4124c4, 6, {0x8b, 0x93, 0xc4, 0x0f, 0x00, 0x00}, "eye transform viewPitch"},
    {0x412557, 6, {0x8d, 0x83, 0x94, 0x00, 0x00, 0x00}, "eye transform object matrix"},
    // RMat3F::set(EulerF) (0x5ed42e, cdecl (mat, euler)) and its register wrapper 0x5ed000
    {0x5ed000, 11, {0x53, 0x8b, 0xda, 0x50, 0x53, 0xe8, 0x24, 0x04, 0x00, 0x00, 0x83}, "RMat3F::set(EulerF)"},
    // setImageTriggerDown: triggerDown at image entry +0x20 (slot 0 entry at Player+0x1678)
    {0x41a953, 6, {0x8a, 0x46, 0x20, 0x84, 0xc0, 0x75}, "setImageTriggerDown triggerDown"},
    {0x41a943, 6, {0x81, 0xc6, 0x78, 0x16, 0x00, 0x00}, "image list (+0x1678)"},
    // getImageTransform (0x419ba0): arm pitch from viewPitch only if the shape override is set or the
    // player is a bot: mov cl,[edi+0x101b]; test cl,cl; je 0x419d21 (arm node)
    {0x419ca6, 10, {0x8a, 0x8f, 0x1b, 0x10, 0x00, 0x00, 0x84, 0xc9, 0x74, 0x71}, "muzzle pitch branch"},
    // ForcePlayerSim.dll replaces these entries with a jump
    {0x41b8cc, 5, {0x53, 0x56, 0x57, 0x8b, 0xfa}, "fireImageProjectile entry"},
    {0x415304, 9, {0x53, 0x56, 0x57, 0x81, 0xc4, 0x78, 0xfd, 0xff, 0xff}, "updateMove entry"},
};

const DWORD TriggerDownCall = 0x413fb7, SetImageTriggerDown = 0x41a8f8;
const DWORD UpdateMoveCall = 0x413ff0, UpdateMove = 0x415304;
const DWORD ImageStateCall = 0x41531f, UpdateImageState = 0x41af68;
const DWORD MuzzleBranch = 0x419ca6, MuzzleFromView = 0x419cb0, MuzzleFromArm = 0x419d21;
const DWORD SetEuler = 0x5ed42e, FireEntry = 0x41b8cc;

// Player fields
const DWORD Flags = 0x4c, OwnerClient = 0x238, Rot = 0x244, Matrix = 0x94, ViewPitch = 0xfc4;
const DWORD LastMove = 0xff0, AiFlag = 0x101b, Image0Id = 0x1680, Image0Trigger = 0x1698;
// PlayerMove: turnRot +0x18, pitch +0x1c
const DWORD MoveTurn = 0x18, MovePitch = 0x1c;

template <class T> T& F(BYTE* p, DWORD off) { return *(T*)(p + off); }

const float TwoPi = 6.28318530718f;
float MaxPitch() { const DWORD bits = 0x3fc49809; return *(const float*)&bits; }

// ---- console --------------------------------------------------------------------------------------

__declspec(naked) const char* __stdcall GetVariable(const char* /*name*/)
{
    __asm {
        push ebx
        mov edx, [esp + 8]
        mov eax, dword ptr ds:[0x6583c4]
        mov ebx, 0x5f3ff8
        call ebx
        pop ebx
        ret 4
    }
}

__declspec(naked) void __stdcall Evaluate(const char* /*text*/)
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
        ret 4
    }
}

bool Pref(const char* name, bool def)
{
    const char* v = GetVariable(name);
    if (!v || !*v) return def;
    return !(v[0] == '0' && v[1] == 0) && _stricmp(v, "false") != 0;
}

bool fixOn = true, fromView = false, diag = false;
DWORD prefsAt;
int leftStock;   // shots the matrix check left stock since the last diag line

void ReadPrefs()
{
    const DWORD now = GetTickCount();
    if (prefsAt && now - prefsAt < 1000) return;
    prefsAt = now ? now : 1;
    fixOn = Pref("pref::aimLagFix", true);
    fromView = Pref("pref::aimFromView", false);
    diag = Pref("pref::aimLagDiag", false);
}

// ---- the advance ----------------------------------------------------------------------------------

typedef void(__cdecl* SetEulerFn)(DWORD* mat, const float* euler); // mat: flags then the 3x3

struct Saved { BYTE* p; DWORD mat[10]; float rotZ, pitch; };
Saved saved;

void Integrate(float& yaw, float& pitch, const BYTE* move)
{
    yaw += *(const float*)(move + MoveTurn);
    if (yaw < 0) yaw += TwoPi;
    else if (yaw > TwoPi) yaw -= TwoPi;
    pitch += *(const float*)(move + MovePitch);
    if (pitch > MaxPitch()) pitch = MaxPitch();
    else if (pitch < -MaxPitch()) pitch = -MaxPitch();
}

// The aim direction the weapon will use: the matrix's heading, tilted by viewPitch.
void Forward(BYTE* p, float out[3])
{
    const float* m = (const float*)(p + Matrix + 4);
    float hx = m[3], hy = m[4], len = sqrtf(hx * hx + hy * hy);   // row 1 = forward (Y-forward engine)
    if (len < 1e-6f) len = 1;
    const float c = cosf(F<float>(p, ViewPitch));
    out[0] = hx / len * c; out[1] = hy / len * c; out[2] = sinf(F<float>(p, ViewPitch));
}

// Advance p's aim by lastPlayerMove and next. Returns false (nothing changed) when the shot stays stock.
bool AdvanceBegin(BYTE* p, const BYTE* next, const char* what)
{
    ReadPrefs();
    if (!fixOn || !next || F<BYTE>(p, AiFlag) || *(const BYTE*)FireEntry != 0x53) return false;
    const SetEulerFn setEuler = (SetEulerFn)SetEuler;
    float* rot = &F<float>(p, Rot);
    DWORD* mat = &F<DWORD>(p, Matrix);

    DWORD check[10];
    check[0] = mat[0];
    setEuler(check, rot);
    for (int i = 1; i < 10; i++)
        if (fabsf(((float*)check)[i] - ((float*)mat)[i]) > 1e-4f) { leftStock++; return false; }

    float before[3];
    if (diag) Forward(p, before);
    saved.p = p;
    memcpy(saved.mat, mat, sizeof saved.mat);
    saved.rotZ = rot[2];
    saved.pitch = F<float>(p, ViewPitch);

    float yaw = rot[2], pitch = saved.pitch;
    Integrate(yaw, pitch, p + LastMove);
    Integrate(yaw, pitch, next);
    const float euler[3] = {rot[0], rot[1], yaw};
    DWORD advanced[10];
    advanced[0] = mat[0];
    setEuler(advanced, euler);
    memcpy(mat, advanced, sizeof advanced);
    rot[2] = yaw;
    F<float>(p, ViewPitch) = pitch;

    if (diag)
    {
        float after[3];
        Forward(p, after);
        float d = before[0] * after[0] + before[1] * after[1] + before[2] * after[2];
        if (d > 1) d = 1;
        if (d < -1) d = -1;
        const float deg = 57.29578f;
        const float qYaw = *(const float*)(p + LastMove + MoveTurn) + *(const float*)(next + MoveTurn);
        const float qPitch = *(const float*)(p + LastMove + MovePitch) + *(const float*)(next + MovePitch);
        char line[200];
        sprintf_s(line, "echo(\"[AIMLAG] client %d %s corrected=%.2f deg (queued yaw=%.2f pitch=%.2f deg), %d left stock\");",
                  F<int>(p, OwnerClient), what, acosf(d) * deg, qYaw * deg, qPitch * deg, leftStock);
        leftStock = 0;
        Evaluate(line);
    }
    return true;
}

void __cdecl AdvanceEnd()
{
    BYTE* p = saved.p;
    memcpy(&F<DWORD>(p, Matrix), saved.mat, sizeof saved.mat);
    F<float>(p, Rot + 8) = saved.rotZ;
    F<float>(p, ViewPitch) = saved.pitch;
}

bool __cdecl TriggerBegin(BYTE* p, const BYTE* next) { return AdvanceBegin(p, next, "fix"); }

bool __cdecl BurstBegin(BYTE* p, const BYTE* next)
{
    return F<int>(p, Image0Id) != -1 && F<BYTE>(p, Image0Trigger) && AdvanceBegin(p, next, "burst");
}

// ---- hooks (Borland register convention: eax = this, edx = 2nd argument; ebx/esi/edi/ebp kept) -----

const BYTE* nextMove;   // this move, for the weapon tick inside updateMove (humans only; 0 outside it)
DWORD setImageTriggerDown = SetImageTriggerDown, updateMove = UpdateMove, updateImageState = UpdateImageState;
DWORD muzzleFromView = MuzzleFromView, muzzleFromArm = MuzzleFromArm;

// At the trigger-down edge: eax = Player (ebx), edx = slot 0, esi = this move.
__declspec(naked) void TriggerThunk()
{
    __asm {
        push eax
        push edx
        push esi
        push eax
        call TriggerBegin
        add esp, 8
        mov ecx, eax
        pop edx
        pop eax
        push ecx
        call dword ptr [setImageTriggerDown]
        pop ecx
        test cl, cl
        jz done
        call AdvanceEnd
    done:
        ret
    }
}

// updateMove(&lastPlayerMove): esi = this move, unless the AI branch already used it.
__declspec(naked) void UpdateMoveThunk()
{
    __asm {
        cmp byte ptr [eax + 0x101b], 0
        jnz call_it
        mov nextMove, esi
    call_it:
        call dword ptr [updateMove]
        mov nextMove, 0
        ret
    }
}

// updateImageState(slot, dt): eax = Player, edx = slot, dt on the stack (the callee pops it).
__declspec(naked) void ImageStateThunk()
{
    __asm {
        test edx, edx
        jnz plain
        cmp nextMove, 0
        jz plain
        push eax
        push edx
        push nextMove
        push eax
        call BurstBegin
        add esp, 8
        mov ecx, eax
        pop edx
        pop eax
        push ecx                    // [esp] flag, [esp+4] return, [esp+8] dt
        push dword ptr [esp + 8]
        call dword ptr [updateImageState]
        pop ecx
        test cl, cl
        jz done
        call AdvanceEnd
    done:
        ret 4
    plain:
        jmp dword ptr [updateImageState]
    }
}

bool __cdecl FromView(BYTE* p)
{
    ReadPrefs();
    return fromView && !(F<BYTE>(p, Flags) & 2) && F<int>(p, OwnerClient) != 0;
}

// Replaces "mov cl,[edi+0x101b]; test cl,cl; je arm" in getImageTransform: edi = Player, eax = arm node
// transform (kept). Bots and, with $pref::aimFromView, humans pitch with the view.
__declspec(naked) void MuzzleThunk()
{
    __asm {
        cmp byte ptr [edi + 0x101b], 0
        jnz view
        push eax
        push edi
        call FromView
        add esp, 4
        mov ecx, eax
        pop eax
        test cl, cl
        jnz view
        jmp dword ptr [muzzleFromArm]
    view:
        jmp dword ptr [muzzleFromView]
    }
}

// ---- activation ---------------------------------------------------------------------------------

bool InImage(DWORD at, DWORD size)
{
    BYTE* base = (BYTE*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    return (DWORD)base == 0x400000 && at >= 0x400000 && at + size <= 0x400000 + nt->OptionalHeader.SizeOfImage;
}

bool Same(DWORD at, const BYTE* bytes, DWORD size) { return InImage(at, size) && memcmp((void*)at, bytes, size) == 0; }

struct Undo { DWORD at; DWORD size; BYTE bytes[10]; };
Undo undo[4];
int undoCount;

bool Write(DWORD at, const BYTE* bytes, DWORD size)
{
    DWORD old;
    if (undoCount == _countof(undo) || size > sizeof undo[0].bytes ||
        !VirtualProtect((void*)at, size, PAGE_EXECUTE_READWRITE, &old))
    {
        printf("AimLag: cannot write at 0x%08lX.\n", at);
        return false;
    }
    Undo& u = undo[undoCount++];
    u.at = at; u.size = size; memcpy(u.bytes, (void*)at, size);
    memcpy((void*)at, bytes, size);
    VirtualProtect((void*)at, size, old, &old);
    return true;
}

void Rollback()
{
    while (undoCount)
    {
        Undo& u = undo[--undoCount];
        DWORD old;
        if (VirtualProtect((void*)u.at, u.size, PAGE_EXECUTE_READWRITE, &old))
        {
            memcpy((void*)u.at, u.bytes, u.size);
            VirtualProtect((void*)u.at, u.size, old, &old);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
}

bool Branch(BYTE op, DWORD at, void* target, DWORD size = 5)
{
    BYTE code[10] = {op};
    const DWORD rel = (DWORD)target - (at + 5);
    memcpy(code + 1, &rel, 4);
    memset(code + 5, 0x90, size - 5);
    return Write(at, code, size);
}

bool Activate()
{
    for (const Check& c : Checks)
        if (!Same(c.at, c.bytes, c.size))
        {
            printf("AimLag: %s differs at 0x%08lX; not the stock 1.11 Tribes.exe, or ForcePlayerSim is loaded.\n",
                   c.name, c.at);
            return false;
        }
    if (!Branch(0xe8, TriggerDownCall, &TriggerThunk) || !Branch(0xe8, UpdateMoveCall, &UpdateMoveThunk) ||
        !Branch(0xe8, ImageStateCall, &ImageStateThunk) || !Branch(0xe9, MuzzleBranch, &MuzzleThunk, 10))
    {
        Rollback();
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    HMODULE self = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       (LPCSTR)&TriggerThunk, &self);
    printf("AimLag loaded: human shots fire along the aim of the move that fired them.\n");
    return true;
}

// mem.dll's plugin object: vtable[0] is a thiscall bool activate(); [+8] must be the double 4.0;
// [+0x10]/[+0x14] the name; [+0x1c] bit 1 = load on a server.
class AimLagPlugin
{
public:
    virtual bool Activate() { return ::Activate(); }
    virtual ~AimLagPlugin() {}

    double interfaceVersion = 4.0;
    const char* name = "AimLag";
    const char* name2 = "AimLag";
    const char* version = "1";
    int flags = 1;
    bool active = false;
};

static_assert(sizeof(void*) == 4, "Build AimLag as 32-bit.");
static_assert(offsetof(AimLagPlugin, interfaceVersion) == 8 && offsetof(AimLagPlugin, name) == 0x10 &&
              offsetof(AimLagPlugin, flags) == 0x1c, "mem.dll plugin layout");

AimLagPlugin* plugin;

} // namespace

extern "C" __declspec(dllexport) AimLagPlugin* getPlugin()
{
    if (!plugin) plugin = new AimLagPlugin;
    return plugin;
}
