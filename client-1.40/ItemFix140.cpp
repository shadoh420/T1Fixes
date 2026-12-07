// ItemFix140: stops a crash of the script commands getItemCount and getItemType in the
// 1.40 client (AfterHope 1.41 exe). Drop ItemFix140.dll into plugins\ (rasadhlp autoPluginLoader).
//
// The two commands find an item by its name in getItemDescriptionType (0x489990). That
// function loops over the item datablocks (group 5) and reads the name (+0x20) of each.
// 1. During the datablock download, the client already has the full item count, but not all
//    the items: when the first datablock of a group arrives, the client sets the count and
//    writes 0 in each slot (DataBlockManager::processEvent 0x434590). It fills a slot when
//    its datablock arrives. A script that asks for an item in this time (for example a HUD
//    that calls getItemCount each second) crashes the game at 0x4899be.
// 2. At start-up, before the client exists, there is no datablock manager (0x6d4fb8 is 0)
//    and the game crashes at 0x48999c. This happens only in a script that runs before the
//    plugin loader, thus this plugin cannot stop it. The check for 0 below is only a guard.
// This plugin replaces getItemDescriptionType with the same loop that skips an empty slot
// (and returns -1, "no item", with no manager). The two commands already accept -1.
// If the bytes of the function are not the expected ones, nothing is patched.
#include <windows.h>
#include <string.h>

static const DWORD Function = 0x489990;    // getItemDescriptionType(name), cdecl
static const DWORD ManagerPointer = 0x6d4fb8;
static const DWORD Lookup = 0x4343a0;      // DataBlockManager::lookupDataBlock(index, group), thiscall
static const int ItemGroup = 5;
static const int CountOffset = 0x106c + ItemGroup * 0x14;  // 0x10d0, as at 0x48999c

// The stock function from its start to the end of the call of lookupDataBlock at 0x4899b9
// (46 bytes). They contain the manager pointer, the count offset and the lookup address.
static const BYTE Expected[] = {
    0xa1, 0xb8, 0x4f, 0x6d, 0x00, 0x53, 0x8b, 0x5c, 0x24, 0x08, 0x56, 0x57,
    0x8b, 0xb8, 0xd0, 0x10, 0x00, 0x00, 0x33, 0xf6, 0x85, 0xff, 0x7e, 0x2e,
    0xeb, 0x06, 0x8d, 0x9b, 0x00, 0x00, 0x00, 0x00,
    0x8b, 0x0d, 0xb8, 0x4f, 0x6d, 0x00, 0x6a, 0x05, 0x56, 0xe8, 0xe2, 0xa9, 0xfa, 0xff };

typedef void* (__fastcall* LookupFn)(void* manager, void* edx, int index, int group);

static int __cdecl ItemType(const char* name) {
    char* manager = *(char**)ManagerPointer;
    if (!manager || !name) return -1;
    int count = *(int*)(manager + CountOffset);
    for (int i = 0; i < count; i++) {
        char* block = (char*)((LookupFn)Lookup)(manager, 0, i, ItemGroup);
        if (!block) continue;  // not downloaded yet
        const char* itemName = *(const char**)(block + 0x20);
        if (itemName && _stricmp(name, itemName) == 0) return i;
    }
    return -1;
}

static bool ExpectedExe() {
    BYTE* base = (BYTE*)GetModuleHandleA(NULL);
    if ((DWORD)base != 0x400000) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    if (Function + sizeof Expected > 0x400000 + nt->OptionalHeader.SizeOfImage) return false;
    return memcmp((void*)Function, Expected, sizeof Expected) == 0;
}

// The plugin loader calls DllMain on its own thread while the game runs. The game can be in
// this function at that time, thus the jump (5 bytes) goes in with one 8-byte atomic write
// (the function starts on a 16-byte boundary): the game sees the old or the new bytes, never
// a part of each.
static bool Patch() {
    volatile LONGLONG* start = (volatile LONGLONG*)Function;
    LONGLONG before = *start, after = before;
    BYTE* code = (BYTE*)&after;
    code[0] = 0xe9;
    *(DWORD*)(code + 1) = (DWORD)&ItemType - (Function + 5);
    DWORD old;
    if (!VirtualProtect((void*)Function, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool done = InterlockedCompareExchange64(start, after, before) == before;
    VirtualProtect((void*)Function, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)Function, 8);
    return done;
}

// No console line: the console script compiler is not thread safe (its lexer state is
// global, 0x40e2f0), and this thread runs at the same time as the game thread. A console
// call here crashed the game at Tribes.exe+0xe314 in a test with -host. The plugin loader
// writes "ItemFix140Plugin" in the console when it loads this DLL.
BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH)
        OutputDebugStringA(!ExpectedExe() ? "ItemFix140: not the expected Tribes.exe; nothing patched\n"
                           : Patch() ? "ItemFix140: patched\n" : "ItemFix140: the patch write failed\n");
    return TRUE;
}
