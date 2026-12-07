// StarFix140: stars on night maps in the Tribes 1.40 client (AfterHope 1.41 exe, MD5 941a5ddb).
//
// StarField::render (0x4dcb30) draws every star at depth 1.0 (fld1 at 0x4dd126 and 0x4dd156)
// with the depth test of the moment. Above the horizon the depth buffer is not 1.0: something
// drawn before the stars leaves 0.9994-0.9997 there in third person and 0.9988-0.9995 in first
// person (glReadPixels in a running game, StarFallLT, 2026-12-07). So the stars fail the test
// and the night sky is black. A constant depth below 1.0 only works where the sky is deeper.
//
// The fix: StarField::render runs with the surface depth mode 0 (no depth test, no depth write,
// FUN_00423390 case 0), and the mode of before is put back after it. The terrain and shapes are
// drawn after the stars, so they still cover them. Tested in first and third person: stars over
// the whole sky, none over terrain, buildings, the player, the weapon or the HUD.
//
// The change is one pointer: slot 1 of the StarField render vtable (0x65fc04) points to the
// wrapper below instead of 0x4dcb30. Render gets the surface from *rc (004dcb30_StarField_render
// line 59); surface vtable +0x144 is the depth mode setter 0x423390, which keeps the mode at +0x158.
#include <windows.h>
#include <string.h>

typedef void(__thiscall* RenderFn)(void* self, void* rc);
typedef void(__thiscall* ModeFn)(void* surface, int mode);
static void** const RENDER_SLOT = (void**)0x65fc08;
static const RenderFn render = (RenderFn)0x4dcb30;
static void* const SET_DEPTH_MODE = (void*)0x423390;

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

static void __fastcall starRender(void* self, void* /*edx*/, void* rc) {
    static bool announced = false;
    if (!announced) {  // on the game thread, not in DllMain
        announced = true;
        Evaluate("echo(\"StarFix140 loaded: stars drawn without the depth test\");");
    }
    char* surface = *(char**)rc;
    void* setter = surface ? (*(void***)surface)[0x144 / 4] : 0;
    if (setter != SET_DEPTH_MODE) {  // not the OpenGL surface: leave it stock
        render(self, rc);
        return;
    }
    int before = *(int*)(surface + 0x158);
    ((ModeFn)setter)(surface, 0);
    render(self, rc);
    ((ModeFn)setter)(surface, before);
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    static const BYTE eval[] = { 0x64, 0xa1, 0x00, 0x00, 0x00, 0x00, 0x6a, 0xff };
    // A different exe: change nothing.
    if ((DWORD)GetModuleHandleA(NULL) != 0x400000 || *RENDER_SLOT != (void*)render ||
        memcmp((void*)0x403aa0, eval, sizeof eval) || memcmp(SET_DEPTH_MODE, "\x8b\x44\x24\x04", 4))
        return TRUE;
    DWORD old;
    VirtualProtect(RENDER_SLOT, 4, PAGE_READWRITE, &old);
    *RENDER_SLOT = (void*)starRender;  // one aligned pointer write: safe while the game runs
    VirtualProtect(RENDER_SLOT, 4, old, &old);
    return TRUE;
}
