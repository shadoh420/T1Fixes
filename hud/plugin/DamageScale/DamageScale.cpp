// DamageScale: damage marks at the correct size on high resolution shape skins.
//
// The game makes a damaged skin from a copy of the base skin. It stamps small 32-bit
// decals ("dskin" bitmaps) on the copy until damageLevel * width * height / 4 pixels are
// covered (Tribes.exe 1.40/1.41 function 0x4d1580, called from 0x4d27d0; the same as the
// 1.50 source program/code/shapebase.cpp:456-497). The decals are made for the stock skin
// size. On a skin that is 4 times larger, each mark is 4 times smaller.
//
// This plugin replaces 0x4d1580 with a copy that stamps each decal pixel as an N x N block,
// at N times the stock place. N = skin width / stock width. The stock width comes from plugins\DamageScale.txt
// (lines "name.png width height", the format of the hrfix lists). If the skin is not in
// the file, N = 1 and the result is the same as stock.
//
// Keep shape skins OFF the hrfix list: shapes do not need the stock size, and a listed
// skin gives a damage copy with the wrong width.
//
// Engine addresses (AfterHope 1.41 Tribes.exe, the "stock" exe of the installs):
//   0x4d1580  the stamp function (__thiscall, this = ShapeBase, arg = the damage copy)
//   0x726530  the file name of the base skin; 0x4d27d0 sets it before the call
//   0x4343a0  DataBlockManager::lookupDataBlock(id, type) (__thiscall)
//   0x6d4fb8  the DataBlockManager
//   0x403a10  CMDConsole::printf; 0x6e284c  the console
// Bitmap fields: +0x10 width, +0x14 height, +0x1c bits per pixel, +0x28 pixels,
// +0x2c flags. ShapeBase: +0x254 data, +0x734 damage skin level. ShapeBaseData +0x50:
// the DamageSkinData id. DamageSkinData: +0x34 count, +0x60 resources (+0x14 bitmap).
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define I32(p, off) (*(int*)((char*)(p) + (off)))
#define PTR(p, off) (*(unsigned char**)((char*)(p) + (off)))

static const char* const SKIN_NAME = (const char*)0x00726530;
static void** const DATABLOCKS = (void**)0x006d4fb8;
static void** const CONSOLE = (void**)0x006e284c;
static unsigned char* const STAMP = (unsigned char*)0x004d1580;

typedef void*(__thiscall* LookupFn)(void* dbm, int id, int type);
typedef void(__cdecl* PrintFn)(void* console, int level, const char* format, ...);
static const LookupFn lookupDataBlock = (LookupFn)0x004343a0;
static const PrintFn consolePrintf = (PrintFn)0x00403a10;

struct Ref { char name[64]; int width, height; };
static Ref refs[4096];
static int refCount = -1;  // -1: the file is not read yet

// The file name with no folder and no extension, in lower case ("Beagle.larmor.bmp" ->
// "beagle.larmor"). The game can ask for ".bmp" and find ".png".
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
	refCount = 0;
	FILE* f;
	if (fopen_s(&f, "plugins\\DamageScale.txt", "r") != 0) {
		consolePrintf(*CONSOLE, 1, "DamageScale: plugins\\DamageScale.txt not found; marks at stock size");
		return;
	}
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
	consolePrintf(*CONSOLE, 1, "DamageScale: %d stock sizes", refCount);
}

// ponytail: linear search; a few thousand names, and the game builds damage skins rarely.
static int scaleFor(const char* skin, int width, int height)
{
	if (refCount < 0) loadRefs();
	char key[64];
	baseName(skin, key, sizeof key);
	for (int i = 0; i < refCount; i++) {
		if (strcmp(refs[i].name, key) == 0) {
			int sx = width / refs[i].width, sy = height / refs[i].height;
			int s = sx < sy ? sx : sy;
			return s < 1 ? 1 : s;
		}
	}
	return 1;
}

// The replacement of 0x4d1580. With n = 1 it does the same as the original, step by step.
static void __fastcall stampDamage(void* shape, void* /*edx*/, void* skin)
{
	char* dskin = (char*)lookupDataBlock(*DATABLOCKS, I32(PTR(shape, 0x254), 0x50), 2);
	if (!dskin || I32(dskin, 0x34) == 0) return;
	int width = I32(skin, 0x10), height = I32(skin, 0x14);
	int bytes = I32(skin, 0x1c) >> 3;
	unsigned char* pixels = PTR(skin, 0x28);
	int target = I32(shape, 0x734) * height * width >> 2;
	if (target <= 0) return;
	int n = scaleFor(SKIN_NAME, width, height);
	consolePrintf(*CONSOLE, 1, "DamageScale: %s %dx%d level %d scale %d", SKIN_NAME, width, height, I32(shape, 0x734), n);

	// The places come from the original sequence in stock coordinates, then times n. Thus a
	// skin of exactly n times the stock size gets the stock pattern, n times larger.
	int stockW = width / n, stockH = height / n;
	unsigned rx = 0x1cc0a03, ry = 0xcbcd7065;
	int coverage = 0, skipped = 0, index = 0;
	do {
		int count = I32(dskin, 0x34);
		if (skipped >= count) return;
		unsigned char* res = PTR(dskin, 0x60 + index * 4);
		unsigned char* decal = res ? PTR(res, 0x14) : 0;
		if (!decal) return;  // the original reads address 0x10 here
		int dw = I32(decal, 0x10), dh = I32(decal, 0x14);
		I32(decal, 0x2c) |= 1;
		if (dw < stockW && dh < stockH) {
			int x = (int)(rx % (unsigned)(stockW - dw)) * n;
			int y = (int)(ry % (unsigned)(stockH - dh)) * n;
			const unsigned char* src = PTR(decal, 0x28);  // rows of dw RGBA pixels
			for (int r = 0; r < dh; r++) {
				for (int c = 0; c < dw; c++, src += 4) {
					if (src[3] < 0xa5) continue;  // the original alpha test
					for (int by = 0; by < n; by++) {
						unsigned char* p = pixels + ((y + r * n + by) * width + x + c * n) * bytes;
						for (int bx = 0; bx < n; bx++, p += bytes) {
							p[0] = src[0];
							p[1] = src[1];
							p[2] = src[2];
							if (bytes == 4) p[3] = 0xff;
						}
					}
				}
			}
			rx += 0x1cc0a03;
			ry += 0xcbcd7065;
			coverage += dw * dh * n * n;
		} else {
			skipped++;
		}
		if (++index >= I32(dskin, 0x34)) index = 0;
	} while (coverage < target);
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID)
{
	if (reason != DLL_PROCESS_ATTACH) return TRUE;
	// Stop if the exe is not the expected build: 0x4d1580 must start with
	// "sub esp, 0x38; push ebx; mov ebx, [esp+0x40]".
	static const unsigned char expect[] = { 0x83, 0xEC, 0x38, 0x53, 0x8B, 0x5C, 0x24, 0x40 };
	if (memcmp(STAMP, expect, sizeof expect) != 0) return TRUE;
	DWORD old;
	VirtualProtect(STAMP, 5, PAGE_EXECUTE_READWRITE, &old);
	STAMP[0] = 0xE9;  // jmp stampDamage
	*(int*)(STAMP + 1) = (int)((unsigned char*)stampDamage - (STAMP + 5));
	VirtualProtect(STAMP, 5, old, &old);
	FlushInstructionCache(GetCurrentProcess(), STAMP, 5);
	return TRUE;
}
