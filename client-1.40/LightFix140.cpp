// LightFix140: dark patches on the terrain next to projectile lights in the Tribes 1.40 client
// (AfterHope 1.41 exe, MD5 941a5ddb).
//
// 1.40 draws the terrain with the Terrain2 renderer (terrRender.cpp in the engine source). A
// square that no light touches uses the block's 4-bit static lightmap, and OpenGL blends it
// smoothly between lixels. A square that a dynamic light touches (blaster, disc, explosions)
// gets its own 9x9 lightmap each frame: prepareLighting 0x5755b0 expands the static lixels into
// a buffer of ints (expandLightMap 0x574b20, steps between lixels 0x5744e0 / 0x5745c0), adds
// each light (0x5746a0), writes the buffer back to 4 bits per channel (collapseLightMap
// 0x574ed0) and uploads that (surface vtable +0x44 = 0x422380 -> 0x426fc0 -> 0x4269a0).
//
// Two steps lose light. The in-between steps are (next - this) >> shift, which rounds a falling
// slope down at each step, and the write-back floors each channel to 4 bits. At night the
// lightmap is 2-3 of 15, so one lost step is 25-50% darker: a lit square shows dark bands
// wherever the baked lighting slopes, and snaps back to the static look at its edge. (Seen on
// Desert_Of_Death: 0.73-0.77 x the static brightness across the band, with the light add
// itself switched off as well.)
//
// The fix keeps the full precision:
// - 0x5744e0 and 0x5745c0 are replaced by steps rounded to the nearest value.
// - The call of collapseLightMap at 0x575648 goes to a wrapper that also keeps the buffer at
//   8 bits per channel. The static path uploads lixel n as (n << 4) | 15, and the expansion
//   reads it as n * 17, so the wrapper maps v to v * 240 / 255 + 15: equal to the static path
//   at the lixels.
// - The call of the 16-bit upload at 0x4223b6 goes to a wrapper that, for that lightmap,
//   uploads the 8-bit 9x9 over the 4-bit one with glTexSubImage2D (the texture is bound).
//   The texture keeps the format the game gave it (0x426720): 5 bits per channel by default,
//   8 with $pref::OpenGL::Use32BitTex. The static lightmaps have the same format.
// Squares without a light, and everything else, are unchanged. The code changes are made on
// the game thread at the first frame.
#include <windows.h>
#include <string.h>

static char** const TRS = (char**)0x753d1c;  // TerrainRenderState*
static const int LMA = 0x5b60;               // Color lmaBuffer[9][9] {int r, g, b; float z}
static const int CUR_BLOCK = 0x58b0;         // TerrainBlock*; +0x10 = dynamicLightMap
static void* const COLLAPSE = (void*)0x574ed0;
static void* const DOWNLOAD16 = (void*)0x426fc0;
static BYTE* const COLLAPSE_CALL = (BYTE*)0x575648;
static BYTE* const DOWNLOAD_CALL = (BYTE*)0x4223b6;
static BYTE* const EXPAND_H = (BYTE*)0x5744e0;
static BYTE* const EXPAND_V = (BYTE*)0x5745c0;
static void** const GL_TEXSUBIMAGE2D = (void**)0x60e374;  // OPENGL32 import

struct Color { int r, g, b; float z; };
typedef void(__cdecl* VoidFn)();
typedef void(WINAPI* TexSubImageFn)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*);

static BYTE lightmap[9][9][4];  // the last collapsed lit-square lightmap, RGBA 8 bits
static void* lightmapBitmap;     // the bitmap it belongs to
static bool lightmapFresh;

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

static Color* lma(int row, int col) { return (Color*)(*TRS + LMA) + row * 9 + col; }

// a + (b - a) * k / size, rounded to the nearest
static int lerp(int a, int b, int k, int shift) { return a + (((b - a) * k + (1 << shift >> 1)) >> shift); }

// lmExpandHorz / lmExpandVert (row, col, shift): fill the 2^shift - 1 entries between
// lma(row, col) and the entry 2^shift further on. z is copied from the first, as in 1.40.
static void __cdecl expandHorz(int row, int col, int shiftArg) {
    int shift = (BYTE)shiftArg, size = 1 << shift;
    Color a = *lma(row, col), b = *lma(row, col + size);
    for (int k = 1; k < size; k++) {
        Color* c = lma(row, col + k);
        c->r = lerp(a.r, b.r, k, shift);
        c->g = lerp(a.g, b.g, k, shift);
        c->b = lerp(a.b, b.b, k, shift);
        c->z = a.z;
    }
}

static void __cdecl expandVert(int row, int col, int shiftArg) {
    int shift = (BYTE)shiftArg, size = 1 << shift;
    Color a = *lma(row, col), b = *lma(row + size, col);
    for (int k = 1; k < size; k++) {
        Color* c = lma(row + k, col);
        c->r = lerp(a.r, b.r, k, shift);
        c->g = lerp(a.g, b.g, k, shift);
        c->b = lerp(a.b, b.b, k, shift);
        c->z = a.z;
    }
}

// n * 17 (the expansion's scale) -> (n << 4) | 15 (the static upload's), clamped
static BYTE toUpload(int v) {
    if (v <= 0) return 15;
    if (v >= 255) return 255;
    return (BYTE)((v * 240 + 127) / 255 + 15);
}

static void __cdecl collapse() {
    static bool announced = false;
    if (!announced) {  // on the game thread, not in DllMain
        announced = true;
        Evaluate("echo(\"LightFix140 loaded: lit terrain squares keep their lightmap precision\");");
    }
    ((VoidFn)COLLAPSE)();  // the 4-bit lightmap, as stock
    for (int j = 0; j < 9; j++)
        for (int i = 0; i < 9; i++) {
            Color* c = lma(j, i);
            lightmap[j][i][0] = toUpload(c->r);
            lightmap[j][i][1] = toUpload(c->g);
            lightmap[j][i][2] = toUpload(c->b);
            lightmap[j][i][3] = 255;
        }
    lightmapBitmap = *(void**)(*(char**)(*TRS + CUR_BLOCK) + 0x10);
    lightmapFresh = true;
}

static void __cdecl afterDownload(void* bitmap) {
    if (bitmap != lightmapBitmap || !lightmapFresh) return;
    lightmapFresh = false;
    // GL_TEXTURE_2D, level 0, at 0,0, 9x9, GL_RGBA, GL_UNSIGNED_BYTE
    ((TexSubImageFn)*GL_TEXSUBIMAGE2D)(0x0de1, 0, 0, 0, 9, 9, 0x1908, 0x1401, lightmap);
}

// thiscall (bitmap, bitmap), ret 8, like 0x426fc0; ecx passes through.
__declspec(naked) static void download16() {
    __asm {
        push dword ptr [esp + 8]
        push dword ptr [esp + 8]
        mov eax, 0x426fc0
        call eax
        push dword ptr [esp + 4]
        call afterDownload
        add esp, 4
        ret 8
    }
}

struct Site { BYTE* at; BYTE op; void* target; DWORD old; };

static bool isRelCall(const BYTE* at, void* target) {
    return at[0] == 0xe8 && *(const int*)(at + 1) == (int)((BYTE*)target - (at + 5));
}

// The checks and the code changes, on the game thread between two frames (see HookSwapBuffers).
static void Install() {
    static const BYTE eval[] = { 0x64, 0xa1, 0x00, 0x00, 0x00, 0x00, 0x6a, 0xff };
    static const BYTE expandH[] = { 0x83, 0xec, 0x10, 0x8b, 0x44, 0x24, 0x14 };
    static const BYTE expandV[] = { 0x83, 0xec, 0x10, 0x8b, 0x54, 0x24, 0x14 };
    // A different exe: change nothing.
    if (memcmp((void*)0x403aa0, eval, sizeof eval) || !isRelCall(COLLAPSE_CALL, COLLAPSE) ||
        !isRelCall(DOWNLOAD_CALL, DOWNLOAD16) || memcmp(EXPAND_H, expandH, sizeof expandH) ||
        memcmp(EXPAND_V, expandV, sizeof expandV) || !*GL_TEXSUBIMAGE2D)
        return;
    Site sites[] = {
        { EXPAND_H, 0xe9, (void*)expandHorz }, { EXPAND_V, 0xe9, (void*)expandVert },
        { DOWNLOAD_CALL, 0xe8, (void*)download16 }, { COLLAPSE_CALL, 0xe8, (void*)collapse },
    };
    const int n = sizeof sites / sizeof sites[0];
    int open = 0;  // every site writable first, or none changed
    while (open < n && VirtualProtect(sites[open].at, 5, PAGE_EXECUTE_READWRITE, &sites[open].old)) open++;
    for (int i = 0; open == n && i < n; i++) {
        sites[i].at[0] = sites[i].op;
        *(int*)(sites[i].at + 1) = (int)((BYTE*)sites[i].target - (sites[i].at + 5));
    }
    // In reverse: two sites share a page, and the first one holds the page's own protection.
    for (int i = open - 1; i >= 0; i--) VirtualProtect(sites[i].at, 5, sites[i].old, &sites[i].old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
}

typedef BOOL(WINAPI* SwapBuffersFn)(HDC);
static SwapBuffersFn realSwapBuffers;

static BOOL WINAPI HookSwapBuffers(HDC dc) {
    static bool installed = false;
    if (!installed) {
        installed = true;
        Install();
    }
    return realSwapBuffers(dc);
}

// The plugin loader runs DllMain on its own thread while the game runs, so the code changes wait
// for the first frame on the game thread (as in SkiFix140). Replacing gdi32 SwapBuffers in the
// import table of Tribes.exe is one pointer write, thus safe while the game thread runs.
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

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH && (DWORD)GetModuleHandleA(NULL) == 0x400000) HookImport();
    return TRUE;
}
