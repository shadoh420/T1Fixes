// HiResHud: high resolution images that the game uses at the stock size.
//
// The game draws a 2D image (HUD, GUI) at the size of its bitmap: a 4x image shows 4x larger.
// HUDs and GUI controls also use the bitmap size to put the image on the screen.
// Interiors (0x4f8840) divide the texture coordinates by the bitmap size: a 4x texture shows
// only its top left quarter, 4x larger.
//
// For each image in plugins\HiResHud.txt (lines "name.png width height": the stock size),
// this plugin:
//   1. When the game loads the image (ResourceManager::load, 0x415fd0) and the image is
//      larger than the stock size by a power of 2: it writes the stock width, height and
//      stride in the bitmap. All the game code then sees the stock size.
//   2. When the game makes the OpenGL texture of the image (0x426ba0) or loads it again
//      (0x426880): it writes the real size for the duration of the call. The texture thus
//      has all the pixels. The 2D texture coordinates (0x422d50: coordinate / pow2(size))
//      stay correct, because pow2(N * size) = N * pow2(size) when N is a power of 2.
//   3. When the game makes the mipmaps of the image (0x4183b0, for interior textures): it
//      writes the real size for the duration of the call. This function also makes a new
//      32-bit copy of the pixels. With the stock size it copies only a part of the pixels.
// The plugin loads nothing in advance and locks nothing. A resource that the game frees and
// loads again goes through step 1 again.
//
// The code changes are made on the game thread: at the first frame (the first call to
// SwapBuffers), not in DllMain. The plugin loader runs DllMain on a different thread while
// the game runs.
//
// Limits (not done):
//   - 16-bit bitmaps (upload 0x426d40, 0x4269a0): not changed.
//   - The update of a rectangle of a bitmap (0x4223d0, 0x426ee0) uses the size in the bitmap.
//     The game uses it for bitmaps that it changes, not for image files.
//   - An image that is not a power of 2 times larger is not changed (a console line tells).
//
// Engine addresses (AfterHope 1.41 Tribes.exe):
//   0x415fd0  ResourceManager::load(name, flag) (__thiscall, ret 8). Returns the resource
//             object; +0x14 is the loaded object (the bitmap for an image).
//   0x426ba0  make the texture (__thiscall, 3 arguments). Called at 0x421336, 0x4218b8,
//             0x422359, 0x422593, 0x423c56, 0x426e6d, 0x426ef9.
//   0x426880  load the texture again (__thiscall, 1 argument). Called at 0x426e8a.
//   0x4183b0  make the mipmaps and a 32-bit copy (__thiscall, 1 argument). Called at
//             0x47bf81, 0x4963fa, 0x5731cd, 0x5892c1.
//   0x403a10  CMDConsole::printf; 0x6e284c  the console
// Bitmap fields: +0x10 width, +0x14 height, +0x18 stride, +0x1c bits per pixel, +0x28 pixels.
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define I32(p, off) (*(int*)((char*)(p) + (off)))
#define PTR(p, off) (*(unsigned char**)((char*)(p) + (off)))

static void** const CONSOLE = (void**)0x006e284c;
typedef void(__cdecl* PrintFn)(void* console, int level, const char* format, ...);
static const PrintFn consolePrintf = (PrintFn)0x00403a10;

static unsigned char* const LOAD = (unsigned char*)0x00415fd0;
static const int LOAD_COPY = 13;  // push -1; push 0x5fffe8; mov eax, fs:[0]
static const unsigned char LOAD_START[LOAD_COPY] = {
	0x6A, 0xFF, 0x68, 0xE8, 0xFF, 0x5F, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
static const unsigned CREATE = 0x00426ba0, RELOAD = 0x00426880;
static const unsigned CREATE_CALLS[] = { 0x421336, 0x4218b8, 0x422359, 0x422593, 0x423c56, 0x426e6d, 0x426ef9 };
static const unsigned RELOAD_CALLS[] = { 0x426e8a };
static const unsigned MIPS = 0x004183b0;
static const unsigned MIPS_CALLS[] = { 0x47bf81, 0x4963fa, 0x5731cd, 0x5892c1 };

typedef void*(__thiscall* LoadFn)(void* manager, const char* name, int flag);
typedef void(__thiscall* CreateFn)(void* cache, void* bitmap, unsigned filter, int stage);
typedef void(__thiscall* ReloadFn)(void* cache, void* bitmap);
typedef void(__thiscall* MipsFn)(void* bitmap, int flag);
static LoadFn loadOriginal;  // the first 13 bytes of 0x415fd0, then a jump back

// ---- The stock sizes (plugins\HiResHud.txt) ----

struct Ref { char name[64]; int width, height; };
static Ref refs[4096];
static int refCount;

// The file name with no folder and no extension, in lower case. The game can ask for
// ".bmp" and find ".png".
static void baseName(const char* in, char* out, size_t size)
{
	const char* s = strrchr(in, '\\');
	const char* t = strrchr(in, '/');
	if (t > s) s = t;
	s = s ? s + 1 : in;
	strncpy_s(out, size, s, _TRUNCATE);
	char* dot = strrchr(out, '.');
	if (dot) *dot = 0;
	_strlwr_s(out, size);
}

static void loadRefs()
{
	FILE* f;
	if (fopen_s(&f, "plugins\\HiResHud.txt", "r") != 0) return;
	char line[256], name[128];
	int w, h;
	while (refCount < (int)(sizeof refs / sizeof refs[0]) && fgets(line, sizeof line, f)) {
		if (sscanf_s(line, "%127s %d %d", name, (unsigned)sizeof name, &w, &h) == 3 && w > 0 && h > 0) {
			baseName(name, refs[refCount].name, sizeof refs[refCount].name);
			refs[refCount].width = w;
			refs[refCount].height = h;
			refCount++;
		}
	}
	fclose(f);
}

// ponytail: linear search; a few hundred names, and the game loads images rarely.
static const Ref* findRef(const char* file)
{
	char key[64];
	baseName(file, key, sizeof key);
	for (int i = 0; i < refCount; i++)
		if (strcmp(refs[i].name, key) == 0) return &refs[i];
	return 0;
}

// ---- The changed bitmaps ----

// One entry for each name of the list (the same index as refs). The resource manager keeps
// one resource for each name, thus a new bitmap for a name replaces the old one: the game
// freed the old one before it loaded the name again.
struct Changed { void* bitmap; void* pixels; int width, height, stride, stockW, stockH, stockStride; };
static Changed changed[sizeof refs / sizeof refs[0]];

static void setSize(void* bitmap, int w, int h, int stride)
{
	I32(bitmap, 0x10) = w;
	I32(bitmap, 0x14) = h;
	I32(bitmap, 0x18) = stride;
}

// The entry of a bitmap that has the stock size from this plugin now. The pixel pointer and
// the size must agree, thus a new bitmap at the address of a freed one is not changed.
static Changed* find(void* bitmap)
{
	if (!bitmap) return 0;
	for (int i = 0; i < refCount; i++) {
		Changed& c = changed[i];
		if (c.bitmap == bitmap && c.pixels == PTR(bitmap, 0x28) &&
			I32(bitmap, 0x10) == c.stockW && I32(bitmap, 0x14) == c.stockH && I32(bitmap, 0x18) == c.stockStride)
			return &c;
	}
	return 0;
}

static bool powerOf2(int n) { return n > 0 && (n & (n - 1)) == 0; }

// Only image files: other resources (for example "bullet.dts") can have the name of an image.
static bool isImageName(const char* name)
{
	const char* dot = strrchr(name, '.');
	return dot && (_stricmp(dot, ".png") == 0 || _stricmp(dot, ".bmp") == 0);
}

static void checkImage(const char* name, void* bitmap)
{
	if (!bitmap || !isImageName(name) || find(bitmap)) return;
	const Ref* ref = findRef(name);
	if (!ref) return;
	int w = I32(bitmap, 0x10), h = I32(bitmap, 0x14);
	if (w == ref->width && h == ref->height) return;  // a stock size file
	int nx = w / ref->width, ny = h / ref->height;
	if (I32(bitmap, 0x1c) == 16 || nx * ref->width != w || ny * ref->height != h || !powerOf2(nx) || !powerOf2(ny)) {
		consolePrintf(*CONSOLE, 1, "HiResHud: %s %dx%d is not a power of 2 times %dx%d; not changed",
			name, w, h, ref->width, ref->height);
		return;
	}
	Changed& c = changed[ref - refs];
	c.bitmap = bitmap;
	c.pixels = PTR(bitmap, 0x28);
	c.width = w;
	c.height = h;
	c.stride = I32(bitmap, 0x18);
	c.stockW = ref->width;
	c.stockH = ref->height;
	c.stockStride = (ref->width + 3) & ~3;
	setSize(bitmap, c.stockW, c.stockH, c.stockStride);
	consolePrintf(*CONSOLE, 1, "HiResHud: %s %dx%d shown as %dx%d", name, w, h, c.stockW, c.stockH);
}

// ---- The replacement functions ----

static void* __fastcall loadResource(void* manager, void* /*edx*/, const char* name, int flag)
{
	void* object = loadOriginal(manager, name, flag);
	if (object && name) checkImage(name, PTR(object, 0x14));
	return object;
}

static void __fastcall createTexture(void* cache, void* /*edx*/, void* bitmap, unsigned filter, int stage)
{
	Changed* c = find(bitmap);
	if (c) setSize(bitmap, c->width, c->height, c->stride);
	((CreateFn)CREATE)(cache, bitmap, filter, stage);
	if (c) setSize(bitmap, c->stockW, c->stockH, c->stockStride);
}

static void __fastcall reloadTexture(void* cache, void* /*edx*/, void* bitmap)
{
	Changed* c = find(bitmap);
	if (c) setSize(bitmap, c->width, c->height, c->stride);
	((ReloadFn)RELOAD)(cache, bitmap);
	if (c) setSize(bitmap, c->stockW, c->stockH, c->stockStride);
}

// The function puts a new pixel buffer in the bitmap. Keep the new pointer in the entry, else
// find() does not find the bitmap at the upload.
static void __fastcall makeMipmaps(void* bitmap, void* /*edx*/, int flag)
{
	Changed* c = find(bitmap);
	if (c) setSize(bitmap, c->width, c->height, c->stride);
	((MipsFn)MIPS)(bitmap, flag);
	if (c) {
		c->pixels = PTR(bitmap, 0x28);
		setSize(bitmap, c->stockW, c->stockH, c->stockStride);
	}
}

// ---- Install ----

static bool callsTo(const unsigned* sites, int count, unsigned target)
{
	for (int i = 0; i < count; i++) {
		unsigned char* p = (unsigned char*)sites[i];
		if (p[0] != 0xE8 || sites[i] + 5 + *(int*)(p + 1) != target) return false;
	}
	return true;
}

static void writeCode(void* at, const void* bytes, int size)
{
	DWORD old;
	VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old);
	memcpy(at, bytes, size);
	VirtualProtect(at, size, old, &old);
	FlushInstructionCache(GetCurrentProcess(), at, size);
}

static void redirectCalls(const unsigned* sites, int count, void* to)
{
	for (int i = 0; i < count; i++) {
		int rel = (int)((unsigned char*)to - (unsigned char*)(sites[i] + 5));
		writeCode((void*)(sites[i] + 1), &rel, 4);
	}
}

// Runs once, on the game thread. All checks pass before the first change.
static void install()
{
	loadRefs();
	if (refCount == 0) {
		// Level 0, plain text: normal without HD textures. Level 1 shows red.
		consolePrintf(*CONSOLE, 0, "HiResHud: no plugins\\HiResHud.txt, HD images off");
		return;
	}
	if (memcmp(LOAD, LOAD_START, LOAD_COPY) != 0 ||
		!callsTo(CREATE_CALLS, sizeof CREATE_CALLS / sizeof CREATE_CALLS[0], CREATE) ||
		!callsTo(RELOAD_CALLS, sizeof RELOAD_CALLS / sizeof RELOAD_CALLS[0], RELOAD) ||
		!callsTo(MIPS_CALLS, sizeof MIPS_CALLS / sizeof MIPS_CALLS[0], MIPS)) {
		consolePrintf(*CONSOLE, 1, "HiResHud: not the expected Tribes.exe; off");
		return;
	}
	unsigned char* tramp = (unsigned char*)VirtualAlloc(0, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	if (!tramp) return;
	memcpy(tramp, LOAD_START, LOAD_COPY);
	tramp[LOAD_COPY] = 0xE9;
	*(int*)(tramp + LOAD_COPY + 1) = (int)((LOAD + LOAD_COPY) - (tramp + LOAD_COPY + 5));
	FlushInstructionCache(GetCurrentProcess(), tramp, 32);
	loadOriginal = (LoadFn)tramp;

	unsigned char jump[LOAD_COPY];
	memset(jump, 0x90, sizeof jump);  // nop after the jump
	jump[0] = 0xE9;
	*(int*)(jump + 1) = (int)((unsigned char*)loadResource - (LOAD + 5));
	writeCode(LOAD, jump, sizeof jump);
	redirectCalls(CREATE_CALLS, sizeof CREATE_CALLS / sizeof CREATE_CALLS[0], createTexture);
	redirectCalls(RELOAD_CALLS, sizeof RELOAD_CALLS / sizeof RELOAD_CALLS[0], reloadTexture);
	redirectCalls(MIPS_CALLS, sizeof MIPS_CALLS / sizeof MIPS_CALLS[0], makeMipmaps);
	consolePrintf(*CONSOLE, 1, "HiResHud: on, %d stock sizes", refCount);
}

// ---- SwapBuffers hook: the first frame runs install() ----

typedef BOOL(WINAPI* SwapBuffersFn)(HDC);
static SwapBuffersFn realSwapBuffers;
static bool installed;

static BOOL WINAPI hookSwapBuffers(HDC dc)
{
	if (!installed) {
		installed = true;
		install();
	}
	return realSwapBuffers(dc);
}

// Replace gdi32 SwapBuffers in the import table of Tribes.exe (as HudKit does). This is one
// pointer write, thus safe while the game thread runs. The hook stays: an other plugin can
// replace the same entry after this one.
static bool hookImport()
{
	char* base = (char*)GetModuleHandleA(0);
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
			if (!VirtualProtect(&addrs->u1.Function, sizeof(addrs->u1.Function), PAGE_READWRITE, &old))
				return false;
			realSwapBuffers = (SwapBuffersFn)addrs->u1.Function;
			addrs->u1.Function = (ULONG_PTR)hookSwapBuffers;
			VirtualProtect(&addrs->u1.Function, sizeof(addrs->u1.Function), old, &old);
			return true;
		}
	}
	return false;
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID)
{
	// Only a pointer write here; the code changes come at the first frame.
	if (reason == DLL_PROCESS_ATTACH && memcmp(LOAD, LOAD_START, LOAD_COPY) == 0)
		hookImport();
	return TRUE;
}
