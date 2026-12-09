// T1Fixes140: all the 1.40 client plugins of T1Fixes in one DLL (AfterHope 1.41 exe).
//
// build.cmd compiles each plugin's own source with its DllMain renamed (/DDllMain=<name>),
// and this DllMain calls them in turn. Each plugin keeps its own checks: on a different exe,
// or without its data file, it does what it does as a separate DLL.
//
// Use this DLL or the separate ones, not both: a second copy finds the code already changed.
#include <windows.h>

BOOL APIENTRY SkiFix140_DllMain(HMODULE, DWORD, LPVOID);
BOOL APIENTRY StarFix140_DllMain(HMODULE, DWORD, LPVOID);
BOOL APIENTRY ItemFix140_DllMain(HMODULE, DWORD, LPVOID);
BOOL APIENTRY LightFix140_DllMain(HMODULE, DWORD, LPVOID);
BOOL APIENTRY HiResHud_DllMain(HMODULE, DWORD, LPVOID);
BOOL APIENTRY DamageScale_DllMain(HMODULE, DWORD, LPVOID);
BOOL APIENTRY HudKit_DllMain(HMODULE, DWORD, LPVOID);

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    SkiFix140_DllMain(module, reason, reserved);
    StarFix140_DllMain(module, reason, reserved);
    ItemFix140_DllMain(module, reason, reserved);
    LightFix140_DllMain(module, reason, reserved);
    HiResHud_DllMain(module, reason, reserved);
    DamageScale_DllMain(module, reason, reserved);
    HudKit_DllMain(module, reason, reserved);
    return TRUE;
}
