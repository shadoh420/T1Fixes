#include "pch.h"
#include "plugin.h"
#include "tribes_140.h"
#include "delayed.h"

UINT* Tribes_Mananger = 0;
UINT* Tribes_Return_Param = 0;
UINT* Tribes_Register_Plugin_Function = (UINT*)0x527fd0;
// The plugin destructor (vtable slot 1). When the game stops, it deletes all plugins:
// FUN_00526630 (called from SimGame::~SimGame 00527ed0) calls slot 1 with flag 1.
// The template used 0x512450 here. That function frees the object, but
// Plugin_Object is static memory, so the game crashed on quit (0xC0000005).
// This destructor frees nothing. It returns "this" and removes its one argument.
__declspec(naked) void plugin_destroy() {
	_asm {
		mov eax, ecx
		ret 4
	}
}

// Slots: consoleCallback, destructor, init, setManager, startFrame, endFrame.
const UINT Plugin_VFTable[6] = { 0x521410, (UINT)plugin_destroy, (UINT)plugin_init, 0x521420, 0x5898c0, (UINT)plugin_endframe };

UINT Plugin_Object[7] = { (UINT)Plugin_VFTable, 0x1337c0de, 0, 0x1337c0de, 0, 0, 0x1337c0de };

//005898C0
__declspec(naked)  void registerPlugin() {
	_asm {
		lea edi, Plugin_Object
		add edi, 0xc;
		mov esi, dword ptr ds:[0x006e284c];
		lea ecx, Plugin_Object
		push ecx;
		mov ecx, esi;
		call dword ptr[Tribes_Register_Plugin_Function];
		ret;
	}
}

/*Sim Plugin memroy
SimPlugin (0xc)
[0] = 6661a0 (replaced with own
[1] = 0
[2] = 0


vtable:
521410
521450
5898c0 //Init
521420
5898c0
5898c0
*/

void HudKit_register();   // hudkit.cpp

void __stdcall plugin_init()
{
	Delayed::Process();
	HudKit_register();
	Plugin_Object[1] = *(UINT*)0x00753194;
	Tribes_Mananger = *(UINT**)0x00753194; //Can be reliably found here
}

void __stdcall plugin_endframe() {
}