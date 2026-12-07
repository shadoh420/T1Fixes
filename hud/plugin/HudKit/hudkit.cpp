// HudKit: console functions for HUD scripts in Tribes 1.40.
//
// Functions in this file:
//   HudKit::getVersion()      Returns the HudKit version. Use it to find if HudKit is loaded.
//   Image::getSize(file)      Returns "width height" of a .png or .bmp file, or "" if not found.
//   Time::getMs()             Returns the milliseconds since HudKit started.
//   Time::elapsed(tag)        Returns the seconds since the last call with the same tag.
//
// The Sprite:: functions are in sprites.cpp.
//
// All retail addresses in this file are for the Tribes 1.40 exe only.

#include "pch.h"
#include "tribes_140.h"
#include <string>
#include <unordered_map>

static const char* HUDKIT_VERSION = "0.2";

void HudKit_registerSprites();   // sprites.cpp

// Retail 1.40 addresses.
static void** const SIMGAME_INSTANCE = (void**)0x007510d8;   // SimGame::get() (00526070)
static void* const RESMANAGER_LOAD = (void*)0x00415fd0;      // ResourceManager::load
static void* const RESMANAGER_UNLOCK = (void*)0x00415850;    // ResourceManager::unlock

static char sReturn[64];

// The signature of a console function. argv[0] is the function name.
// HK_ARGS removes the name, so argv[0] is the first script argument.
#define HK_FUNCTION(fn) static const char* __cdecl fn(void*, int, int argc, const char** argv)
#define HK_ARGS() argc--; argv++

// Call a __thiscall function with two stack arguments.
// The function can remove one or two arguments from the stack. This code
// sets the stack pointer back after the call, so both cases are safe.
static void* callThis2(void* fn, void* self, int arg1, int arg2) {
	void* result;
	__asm {
		mov esi, esp
		push arg2
		push arg1
		mov ecx, self
		call fn
		mov esp, esi
		mov result, eax
	}
	return result;
}

// Get the client ResourceManager. This is the same path that the
// formatted-text control uses for <B> bitmaps (formatControlString 005529f0).
static void* getResourceManager() {
	char* game = (char*)*SIMGAME_INSTANCE;
	if (!game)
		return 0;
	char* managerBase = *(char**)(game + 0x88);   // SimGame::getManager(0) (00526050)
	if (!managerBase)
		return 0;
	void* manager = managerBase + 4;
	void** vtable = *(void***)manager;
	char* simResource = (char*)callThis2(vtable[0x6c / 4], manager, 2, 0);
	if (!simResource)
		return 0;
	return *(void**)(simResource + 0x6c);
}

static bool hasImageExtension(const char* name) {
	const char* dot = strrchr(name, '.');
	return dot && (!_stricmp(dot, ".png") || !_stricmp(dot, ".bmp"));
}

// Load a bitmap with the game's ResourceManager. The search is the same as for
// <B> bitmaps: config first, then mods, then base, loose files and files in zips.
// Returns the ResourceObject, or 0. The resource pointer is at +0x14 (five list
// pointers come first). When you are done, call HudKit_unlockResource.
void* HudKit_loadResource(const char* file, void** rmOut) {
	// Only bitmaps: other resource types do not have a width and a height.
	if (!hasImageExtension(file))
		return 0;
	void* rm = getResourceManager();
	if (!rm)
		return 0;
	void* object = callThis2(RESMANAGER_LOAD, rm, (int)file, 0);
	if (object && !*(void**)((char*)object + 0x14)) {
		callThis2(RESMANAGER_UNLOCK, rm, (int)object, 0);
		return 0;
	}
	*rmOut = rm;
	return object;
}

// load() locks the resource. Unlock it again, or it stays in memory.
void HudKit_unlockResource(void* rm, void* object) {
	if (rm && object)
		callThis2(RESMANAGER_UNLOCK, rm, (int)object, 0);
}

HK_FUNCTION(hk_getVersion) {
	return HUDKIT_VERSION;
}

// Image::getSize("Modules/SkiJet/SkiJetSky.png") returns "224 96".
HK_FUNCTION(hk_imageGetSize) {
	HK_ARGS();
	if (argc != 1) {
		Tribes::Echo("Image::getSize(file);");
		return Tribes::Blank;
	}
	void* rm = 0;
	char* object = (char*)HudKit_loadResource(argv[0], &rm);
	if (!object)
		return Tribes::Blank;
	// GFXBitmap: width is at +0x10 and height is at +0x14 (formatControlString reads +0x10).
	char* bitmap = *(char**)(object + 0x14);
	sprintf_s(sReturn, "%d %d", *(int*)(bitmap + 0x10), *(int*)(bitmap + 0x14));
	HudKit_unlockResource(rm, object);
	return sReturn;
}

static LARGE_INTEGER sFrequency;
static LARGE_INTEGER sStart;
static std::unordered_map<std::string, LONGLONG> sLastCall;

static LONGLONG now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

// Time::getMs() returns whole milliseconds since HudKit started.
// Script numbers are 32-bit floats. After approximately 4.6 hours, the value
// is too large for 1 ms precision. For a game loop, use Time::elapsed.
HK_FUNCTION(hk_timeGetMs) {
	sprintf_s(sReturn, "%lld", (now() - sStart.QuadPart) * 1000 / sFrequency.QuadPart);
	return sReturn;
}

// Time::elapsed("SkiJet") returns the seconds since the last call with "SkiJet".
// The first call with a tag returns 0. Each tag has its own clock.
HK_FUNCTION(hk_timeElapsed) {
	HK_ARGS();
	if (argc != 1) {
		Tribes::Echo("Time::elapsed(tag);");
		return Tribes::Zero;
	}
	LONGLONG t = now();
	auto found = sLastCall.find(argv[0]);
	double seconds = 0;
	if (found != sLastCall.end())
		seconds = double(t - found->second) / double(sFrequency.QuadPart);
	sLastCall[argv[0]] = t;
	sprintf_s(sReturn, "%.6f", seconds);
	return sReturn;
}

// Add the HudKit functions to the console. plugin_init calls this function.
// Do not add functions from static constructors: the order of static
// constructors in different files is not known.
void HudKit_register() {
	if (!sFrequency.QuadPart) {
		QueryPerformanceFrequency(&sFrequency);
		QueryPerformanceCounter(&sStart);
	}
	Tribes::AddFunction("HudKit::getVersion", hk_getVersion);
	Tribes::AddFunction("Image::getSize", hk_imageGetSize);
	Tribes::AddFunction("Time::getMs", hk_timeGetMs);
	Tribes::AddFunction("Time::elapsed", hk_timeElapsed);
	HudKit_registerSprites();
}
