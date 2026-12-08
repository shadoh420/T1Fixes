// ConsolePoll: Tribes 1.11 server plugin for mem.dll's PluginLoader (stock 1.11 Tribes.exe).
//
// A dedicated server's console window checks for typed input on every pass of the main loop:
// SimWinConsolePlugin::endFrame (0x51dbdc) calls GetNumberOfConsoleInputEvents each frame. Under Wine that
// call is a round trip through wineserver to conhost.exe, so the server pays it hundreds of times a second
// (about 300 under a stock loop) to notice keys that arrive a few times a minute.
//
// This plugin answers that call from a cache: the real check runs at most every 100 ms; in between, it
// reports no input. Typing in the console still works (keys wait for the next real check, at most 100 ms).
// Console output is not changed. If you never use the console window, $WinConsoleEnabled = false; in the
// server config removes both the input check and the output, and this plugin is not needed.
//
// Install: copy ConsolePoll.dll to plugins\ and add  $PluginLoader::ConsolePoll = True;  to
// plugins\scripts\PluginLoader.cs. Every byte it relies on is checked first; on any mismatch it changes
// nothing and declines to load.
//
// Build: build.cmd (32-bit, static CRT).

#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace {

// SimWinConsolePlugin::endFrame: if winConsoleEnabled ([ebx+0x10]):
// GetNumberOfConsoleInputEvents(stdIn = [ebx+0x18], &numEvents) through the import thunk; skip if none.
const BYTE PollNative[] = {
    0x8a, 0x43, 0x10, 0x84, 0xc0, 0x0f, 0x84, 0xbf, 0x03, 0x00, 0x00, 0x54, 0x8b, 0x53, 0x18, 0x52,
    0xe8, 0x99, 0xf3, 0x0e, 0x00, 0x8b, 0x0c, 0x24, 0x85, 0xc9, 0x0f, 0x84, 0xaa, 0x03, 0x00, 0x00};
const DWORD PollAt = 0x51dbe8;
// The import thunk (jmp [0x7b9330]); the call above is the only one through it.
const BYTE ThunkNative[] = {0xff, 0x25, 0x30, 0x93, 0x7b, 0x00};
const DWORD ThunkAt = 0x60cf96;
const DWORD Slot = 0x7b9330;
const DWORD IntervalMs = 100;

typedef BOOL (WINAPI* PollFn)(HANDLE, LPDWORD);
PollFn realPoll;
DWORD lastPoll;

BOOL WINAPI PollHook(HANDLE input, LPDWORD count)
{
    const DWORD now = GetTickCount();
    if (now - lastPoll < IntervalMs)
    {
        *count = 0;
        return TRUE;
    }
    lastPoll = now;
    return realPoll(input, count);
}

bool Same(DWORD at, const BYTE* bytes, DWORD size)
{
    BYTE* base = (BYTE*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    return (DWORD)base == 0x400000 && at >= 0x400000 && at + size <= 0x400000 + nt->OptionalHeader.SizeOfImage &&
           memcmp((void*)at, bytes, size) == 0;
}

bool Activate()
{
    if (!Same(PollAt, PollNative, sizeof PollNative) || !Same(ThunkAt, ThunkNative, sizeof ThunkNative))
    {
        printf("ConsolePoll: not the stock 1.11 Tribes.exe; not loading.\n");
        return false;
    }
    realPoll = *(PollFn*)Slot;
    if (!realPoll)
    {
        printf("ConsolePoll: GetNumberOfConsoleInputEvents is not imported yet.\n");
        return false;
    }
    const DWORD hook = (DWORD)&PollHook;
    DWORD old;
    if (!VirtualProtect((void*)Slot, 4, PAGE_EXECUTE_READWRITE, &old))
    {
        printf("ConsolePoll: cannot write the import slot.\n");
        return false;
    }
    *(DWORD*)Slot = hook;
    VirtualProtect((void*)Slot, 4, old, &old);
    printf("ConsolePoll loaded: console input is checked every %lu ms instead of every frame.\n", IntervalMs);
    return true;
}

// mem.dll's plugin object: vtable[0] is a thiscall bool activate(); [+8] must be the double 4.0;
// [+0x10]/[+0x14] the name; [+0x1c] bit 1 = load on a server.
class ConsolePollPlugin
{
public:
    virtual bool Activate() { return ::Activate(); }
    virtual ~ConsolePollPlugin() {}

    double interfaceVersion = 4.0;
    const char* name = "ConsolePoll";
    const char* name2 = "ConsolePoll";
    const char* version = "1";
    int flags = 1;
    bool active = false;
};

static_assert(sizeof(void*) == 4, "Build ConsolePoll as 32-bit.");
static_assert(offsetof(ConsolePollPlugin, interfaceVersion) == 8 && offsetof(ConsolePollPlugin, name) == 0x10 &&
              offsetof(ConsolePollPlugin, flags) == 0x1c, "mem.dll plugin layout");

ConsolePollPlugin* plugin;

} // namespace

extern "C" __declspec(dllexport) ConsolePollPlugin* getPlugin()
{
    if (!plugin) plugin = new ConsolePollPlugin;
    return plugin;
}
