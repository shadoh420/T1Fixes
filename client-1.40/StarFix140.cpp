// StarFix140: stars on night maps in the Tribes 1.40 client (AfterHope 1.41 exe, MD5 941a5ddb).
//
// StarField::render (0x4dcb30) gives every star the depth 1.0: fld1 at 0x4dd126 (rect draw,
// surface vtable +0xf8) and at 0x4dd156 (point draw, vtable +0xe8). 1.11 and the 1.50 source
// give each star its projected depth (program/code/StarField.cpp:551,553). On the 1.40 surface
// a star at depth 1.0 is not seen, so night skies are black. With fld1 changed to fldz in a
// running game, the stars showed, but in front of the terrain (test of 2026-12-07).
//
// This plugin loads $StarFix::depth in place of 1.0. The value must be below 1.0 (else no
// stars) and behind the terrain (else stars over the hills). Default 0.9999.
//
// Both sites hold "fld1; mov ecx, [esp+0x28]" (6 bytes, no jump lands inside them). Each
// becomes "jmp stub; nop"; the stub loads the depth, does the mov and jumps back.
#include <windows.h>
#include <string.h>

static float g_depth = 0.9999f;  // $StarFix::depth

static DWORD RectResume = 0x4dd12c;
static DWORD PointResume = 0x4dd15c;

__declspec(naked) static void RectDepth() {
    __asm {
        fld dword ptr [g_depth]
        mov ecx, dword ptr [esp + 0x28]
        jmp dword ptr [RectResume]
    }
}

__declspec(naked) static void PointDepth() {
    __asm {
        fld dword ptr [g_depth]
        mov ecx, dword ptr [esp + 0x28]
        jmp dword ptr [PointResume]
    }
}

// Console object at 0x6e284c; addVariable 0x403560 is thiscall (id, name, type, address),
// ret 0x10; evaluate 0x403aa0 is thiscall (text, echo, file, privilege). The same calls as
// SkiFix140.cpp. Type 3 = Float (darkstar/console/inc/console.h:66-70).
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

static const BYTE Site[] = { 0xd9, 0xe8, 0x8b, 0x4c, 0x24, 0x28 };  // fld1; mov ecx, [esp+0x28]

static void Hook(BYTE* at, void* stub) {
    DWORD old;
    VirtualProtect(at, 6, PAGE_EXECUTE_READWRITE, &old);
    at[0] = 0xe9;
    *(int*)(at + 1) = (int)((BYTE*)stub - (at + 5));
    at[5] = 0x90;
    VirtualProtect(at, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 6);
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    BYTE* rect = (BYTE*)0x4dd126;
    BYTE* point = (BYTE*)0x4dd156;
    static const BYTE addVar[] = { 0x8b, 0x44, 0x24, 0x10, 0x8b, 0x4c, 0x24, 0x0c };
    static const BYTE eval[] = { 0x64, 0xa1, 0x00, 0x00, 0x00, 0x00, 0x6a, 0xff };
    // A different exe: change nothing.
    if ((DWORD)GetModuleHandleA(NULL) != 0x400000 || memcmp(rect, Site, 6) || memcmp(point, Site, 6) ||
        memcmp((void*)0x403560, addVar, 8) || memcmp((void*)0x403aa0, eval, 8) || !*(DWORD*)0x6e284c)
        return TRUE;
    Hook(rect, RectDepth);
    Hook(point, PointDepth);
    AddVariable("StarFix::depth", 3, &g_depth);
    Evaluate("echo(\"StarFix140 loaded: star depth \" @ $StarFix::depth);");
    return TRUE;
}
