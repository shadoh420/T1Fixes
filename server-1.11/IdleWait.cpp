// IdleWait: Tribes 1.11 server plugin for mem.dll's PluginLoader (stock 1.11 Tribes.exe).
//
// A dedicated 1.11 server ends every pass of its main loop with Sleep(1) (0x4ebc5c), but the
// simulation only advances in 32 ms ticks. Under Wine the loop runs about 320 times a second, and
// each pass costs a round trip through wineserver, so an empty server uses about a quarter of a CPU
// core doing nothing. On Windows the same loop runs about 64 times a second.
//
// This plugin replaces that Sleep(1) with a wait on the server's UDP sockets. The wait ends at the
// earliest of:
//   - the next 32 ms tick (computed from the game's own frame clock);
//   - the next packet due to a connected client (each stream's checkPacketSend gates, read right after
//     it runs in the same frame: send interval, sequence cap, window, needsReply);
//   - the first datagram to arrive.
// The frame that did the work under Sleep(1) still runs, at the same moment or sooner. Work due sooner
// than the stock Sleep(1) takes (its running cost is measured: ~15.6 ms on Windows, 1-3 ms under Wine)
// gets the stock Sleep(1). A datagram can end a wait sooner than that, so each one is read at once; only
// every 8th wake in a row that ends early also takes the stock Sleep(1). So under a datagram flood the
// loop can run more often than on stock (measured under Wine: ~30 loops/s empty, up to ~380 loops/s at
// ~1,550 datagrams/s, ticks still on time); otherwise it never runs more often than stock's.
//
// Known limit: VC pings and resends are not modelled; the wait is capped at the next tick, so they run
// at most 32 ms late (VCProtocol::checkTimeout runs at 3,000 ms intervals). Mirror checkTimeout if that
// ever matters.
//
// Send clock: stock checkPacketSend gates on GetTickCount, which moves in ~15.6 ms steps on Windows
// and, under Wine, follows a value wineserver updates about every 16 ms (later under load). A send
// therefore leaves up to one such step after it is due, and no wait can know when the step comes.
// While the occupied wait is on, checkPacketSend reads a 1 ms clock (QueryPerformanceCounter, on the
// GetTickCount epoch) instead: each send unlocks when it is due, and the wait ends then.
// On Windows a wait still ends on the 15.6 ms timer, as stock's Sleep(1) does.
//
// Prefs (read once a second):
//   $pref::serverIdleWait = 0;      stock Sleep(1) always
//   $pref::serverOccupiedWait = 0;  stock Sleep(1) while any client is connected
//   $pref::serverWaitStats = 1;     every 10 s, echo loops/s, tick and send lateness to the console
//
// Install: copy IdleWait.dll to plugins\ and add  $PluginLoader::IdleWait = True;  to
// plugins\scripts\PluginLoader.cs. Every byte it relies on is checked first; on any mismatch it
// changes nothing and declines to load.
//
// Build: build.cmd (32-bit, static CRT).

#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>

#pragma comment(lib, "ws2_32.lib")

namespace {

// ---- native code this relies on -----------------------------------------------------------------

struct Check { DWORD at; DWORD size; const BYTE* bytes; const char* name; };

// FearMain idle (0x4ebc34, ebx = this, [ebx+0x10] = SimGame): after serverProcess,
// mov edx,[0x6a83b0] (client manager); test; je; push 0; call Sleep; jmp; push 1; call Sleep
const BYTE IdleNative[] = {
    0x8b, 0x15, 0xb0, 0x83, 0x6a, 0x00, 0x85, 0xd2, 0x74, 0x09, 0x6a, 0x00, 0xe8, 0x28, 0x14, 0x12,
    0x00, 0xeb, 0x07, 0x6a, 0x01, 0xe8, 0x1f, 0x14, 0x12, 0x00};
const DWORD IdleSleepCall = 0x4ebc5c;          // the Sleep(1) call (dedicated server, no client world)
// FearGame::serverProcess (0x4eba40): finalTime from frameStart (SimGame +0x1c0); sg.lastTime =
// sg.currentTime (0x6a8418, 0x6a841c)
const BYTE TickNative[] = {
    0x8b, 0x96, 0xc0, 0x01, 0x00, 0x00, 0x8b, 0x0d, 0x1c, 0x84, 0x6a, 0x00, 0x89, 0x14, 0x24, 0x8b,
    0x96, 0xc4, 0x01, 0x00, 0x00, 0x89, 0x0d, 0x18, 0x84, 0x6a, 0x00, 0x89, 0x54, 0x24, 0x04, 0xdd,
    0x04, 0x24, 0xd8, 0x0d, 0x28, 0xbc, 0x4e, 0x00, 0xe8, 0x87, 0xc6, 0xf9, 0xff, 0x8b, 0xe8};
// ... then for each member of PacketStreamSet (0x26): mov eax,[ebx]; call checkPacketSend
const BYTE SendLoopNative[] = {
    0xba, 0x26, 0x00, 0x00, 0x00, 0x8b, 0xc7, 0x8b, 0x08, 0xff, 0x51, 0x68, 0x8b, 0xf0, 0x8b, 0x5e,
    0x58, 0xeb, 0x0a, 0x8b, 0x03, 0xe8, 0x22, 0x51, 0x06, 0x00};
const DWORD SendCall = 0x4ebc05;
const DWORD CheckPacketSend = 0x550d2c;
const DWORD SendClockCall = 0x550d35;          // its "call GetTickCount" (curTime), the only clock read
// SimGame::startFrame: frameStart (+0x1c0) = timer(+0x1a8).getElapsed() * timeScale(+0x1e0) + timeOffset(+0x1d8)
const BYTE StartFrameNative[] = {
    0x53, 0x56, 0x8b, 0xd8, 0x8d, 0x83, 0xa8, 0x01, 0x00, 0x00, 0xe8, 0xc9, 0x77, 0x07, 0x00, 0xdd,
    0x9b, 0xc8, 0x01, 0x00, 0x00, 0xdd, 0x83, 0xc8, 0x01, 0x00, 0x00, 0xdc, 0x8b, 0xe0, 0x01, 0x00,
    0x00, 0xdc, 0x83, 0xd8, 0x01, 0x00, 0x00};
const DWORD GetElapsed = 0x584adc;             // Timer::getElapsed, eax = timer, result in st0
const BYTE GetElapsedNative[] = {
    0x53, 0x8b, 0xd8, 0x83, 0xc4, 0xe8, 0x8a, 0x03, 0x84, 0xc0, 0x74, 0x26, 0x54, 0xe8, 0x38, 0x85,
    0x08, 0x00, 0x8b, 0x04, 0x24, 0x8b, 0x54, 0x24, 0x04, 0x2b, 0x43, 0x04, 0x1b, 0x53, 0x08, 0x89,
    0x44, 0x24, 0x08, 0x89, 0x54, 0x24, 0x0c, 0xdf, 0x6c, 0x24, 0x08, 0xdc, 0x4b, 0x0c, 0xeb, 0x20,
    0xeb, 0x1e, 0xe8, 0xad, 0x84, 0x08, 0x00, 0x8b, 0x4b, 0x14, 0x2b, 0xc1, 0x89, 0x44, 0x24, 0x10,
    0x33, 0xc0, 0x89, 0x44, 0x24, 0x14, 0xdf, 0x6c, 0x24, 0x10, 0xdc, 0x0d, 0x34, 0x4b, 0x58, 0x00,
    0x83, 0xc4, 0x18, 0x5b, 0xc3};
// PacketStream::checkPacketSend gates, mirrored in SendWait below. ebx = stream: curTime =
// GetTickCount(); delay = curRate.updateDelay (+0x9bc); connection (+0x6c) state (+0xc) == 3 and
// !windowFull (vtable +0x10); ReplyMode (+0x9e8 == 1) x1.5; currentTime (0x63efb0) && mode != 4 ->
// sim clock path; seq cap 1000/delay vs packetSeq (+0x9b4) - lastPacketRecvd (+0x9b8); needsReply
// (+0x9ec); curTime - lastUpdate (+0x70) < delay
const BYTE CheckPacketSendNative[] = {
    0x53, 0x56, 0x57, 0x55, 0x83, 0xc4, 0xc8, 0x8b, 0xd8, 0xe8, 0x86, 0xc2, 0x0b, 0x00, 0x89, 0x04,
    0x24, 0x8b, 0xb3, 0xbc, 0x09, 0x00, 0x00, 0x8b, 0x43, 0x6c, 0x85, 0xc0, 0x0f, 0x84, 0xdb, 0x02,
    0x00, 0x00, 0x8b, 0x43, 0x6c, 0x8b, 0x50, 0x0c, 0x83, 0xfa, 0x03, 0x0f, 0x85, 0xcc, 0x02, 0x00,
    0x00, 0x8b, 0x10, 0xff, 0x52, 0x10, 0x84, 0xc0, 0x0f, 0x85, 0xbf, 0x02, 0x00, 0x00, 0x8b, 0x8b,
    0xe8, 0x09, 0x00, 0x00, 0x49, 0x75, 0x06, 0x8b, 0xc6, 0xd1, 0xe8, 0x03, 0xf0, 0xa1, 0xb0, 0xef,
    0x63, 0x00, 0x85, 0xc0, 0x74, 0x54, 0x8b, 0x93, 0xe8, 0x09, 0x00, 0x00, 0x83, 0xfa, 0x04, 0x74,
    0x49, 0x8b, 0x0d, 0xb4, 0xef, 0x63, 0x00, 0x83, 0xf9, 0x20, 0x73, 0x0a, 0xc7, 0x05, 0xb4, 0xef,
    0x63, 0x00, 0x20, 0x00, 0x00, 0x00, 0x8b, 0x53, 0x70, 0x8b, 0x0d, 0xb4, 0xef, 0x63, 0x00, 0x03,
    0xd1, 0x3b, 0xc2, 0x0f, 0x82, 0x74, 0x02, 0x00, 0x00, 0xb8, 0xe8, 0x03, 0x00, 0x00, 0x33, 0xd2,
    0xf7, 0xf1, 0x8b, 0x8b, 0xb4, 0x09, 0x00, 0x00, 0x8b, 0x93, 0xb8, 0x09, 0x00, 0x00, 0x2b, 0xca,
    0x3b, 0xc1, 0x0f, 0x82, 0x55, 0x02, 0x00, 0x00, 0xeb, 0x39, 0xb8, 0xe8, 0x03, 0x00, 0x00, 0x33,
    0xd2, 0xf7, 0xf6, 0x8b, 0x8b, 0xb4, 0x09, 0x00, 0x00, 0x8b, 0x93, 0xb8, 0x09, 0x00, 0x00, 0x2b,
    0xca, 0x3b, 0xc1, 0x0f, 0x82, 0x34, 0x02, 0x00, 0x00, 0x8a, 0x83, 0xec, 0x09, 0x00, 0x00, 0x84,
    0xc0, 0x75, 0x10, 0x8b, 0x0c, 0x24, 0x8b, 0x43, 0x70, 0x2b, 0xc8, 0x3b, 0xf1, 0x0f, 0x87, 0x1a,
    0x02, 0x00, 0x00};
// ... and lastUpdate is written only when the packet had content (nUsed at [esp+4]); an empty build
// leaves the stream due, so SendWait treats "due but not sent" as waiting for new content.
const BYTE LastUpdateNative[] = {
    0x8a, 0x4c, 0x24, 0x04, 0x84, 0xc9, 0x74, 0x14, 0xa1, 0xb0, 0xef, 0x63, 0x00, 0x85, 0xc0, 0x74,
    0x05, 0x89, 0x43, 0x70, 0xeb, 0x06, 0x8b, 0x14, 0x24, 0x89, 0x53, 0x70};
// CMDConsole::getVariable (edx = name; never returns NULL) and evaluate
const BYTE GetVariableNative[] = {0x53, 0x8b, 0xda, 0x8b, 0xc3, 0xe8, 0x22, 0xf3, 0xff, 0xff};
const BYTE EvaluateNative[] = {0x55, 0x8b, 0xec, 0x53, 0x56, 0x57, 0x8b, 0xf2};
const DWORD ConsolePointer = 0x6583c4;
// recvfrom import thunk: jmp [0x7b94bc]. The slot is swapped to learn the server's sockets; no code
// bytes change near the receive loop, so other plugins that patch it are not affected.
const BYTE RecvFromThunkNative[] = {0xff, 0x25, 0xbc, 0x94, 0x7b, 0x00};
const DWORD RecvFromSlot = 0x7b94bc;

const Check Checks[] = {
    {0x4ebc47, sizeof IdleNative, IdleNative, "main loop Sleep"},
    {0x4eba88, sizeof TickNative, TickNative, "serverProcess tick"},
    {0x4ebbf0, sizeof SendLoopNative, SendLoopNative, "serverProcess send loop"},
    {0x50d304, sizeof StartFrameNative, StartFrameNative, "SimGame::startFrame"},
    {GetElapsed, sizeof GetElapsedNative, GetElapsedNative, "Timer::getElapsed"},
    {CheckPacketSend, sizeof CheckPacketSendNative, CheckPacketSendNative, "PacketStream::checkPacketSend"},
    {0x551002, sizeof LastUpdateNative, LastUpdateNative, "checkPacketSend lastUpdate"},
    {0x5f3ff8, sizeof GetVariableNative, GetVariableNative, "CMDConsole::getVariable"},
    {0x5f41a8, sizeof EvaluateNative, EvaluateNative, "CMDConsole::evaluate"},
    {0x60d146, sizeof RecvFromThunkNative, RecvFromThunkNative, "recvfrom thunk"},
};

// Game state read each frame.
DWORD& TickTime = *(DWORD*)0x6a841c;           // sg.currentTime, a multiple of 32
const DWORD& SimClockSend = *(DWORD*)0x63efb0; // PacketStream::currentTime (demo playback only)
enum : DWORD {
    GameServerWorld = 0x7c, GameTimer = 0x1a8, GameFrameStart = 0x1c0, GameTimeOffset = 0x1d8, GameTimeScale = 0x1e0,
    PsLastUpdate = 0x70, PsConnection = 0x6c, PsPacketSeq = 0x9b4, PsLastRecvd = 0x9b8, PsDelay = 0x9bc,
    PsMode = 0x9e8, PsNeedsReply = 0x9ec, VcState = 0xc,
};
enum : DWORD { ReplyMode = 1, ServerMode = 4, VcConnected = 3, NoTimer = 0xffffffff };

template <class T> T At(const BYTE* p, DWORD offset) { return *(const T*)(p + offset); }

// ---- calls into the game (Borland register convention) ------------------------------------------

__declspec(naked) double __stdcall Elapsed(BYTE* /*timer*/)
{
    __asm {
        mov eax, [esp + 4]
        mov ecx, 0x584adc
        call ecx                    // st0 = seconds; keeps ebx, esi, edi, ebp
        ret 4
    }
}

__declspec(naked) bool __stdcall WindowFull(BYTE* /*vc*/)
{
    __asm {
        mov eax, [esp + 4]
        mov edx, [eax]
        call dword ptr [edx + 0x10] // al
        ret 4
    }
}

__declspec(naked) const char* __stdcall GetVariable(const char* /*name*/)
{
    __asm {
        push ebx
        mov edx, [esp + 8]
        mov eax, dword ptr ds:[0x6583c4]
        mov ebx, 0x5f3ff8
        call ebx
        pop ebx
        ret 4
    }
}

__declspec(naked) void __stdcall Evaluate(const char* /*text*/)
{
    __asm {
        push ebx
        mov edx, [esp + 8]
        push 0
        push 0
        mov eax, dword ptr ds:[0x6583c4]
        xor ecx, ecx
        mov ebx, 0x5f41a8
        call ebx
        pop ebx
        ret 4
    }
}

// ---- state ----------------------------------------------------------------------------------------

bool prefIdle = true, prefOccupied = true, prefStats = false;
bool fineSendClock;              // checkPacketSend reads FineTick (both waits on), else GetTickCount
bool consoleFreed, announced;
int fastWakes;
LONGLONG qpcBase;
DWORD tickBase;
DWORD prefsReadAt;

SOCKET sockets[4];
int socketCount;

typedef int (WINAPI* RecvFromFn)(SOCKET, char*, int, int, sockaddr*, int*);
RecvFromFn realRecvFrom;

// Per frame: the soonest send over all streams, and how many streams ran.
DWORD frameSendWait = NoTimer;
int frameStreams;
// checkPacketSend bookkeeping for the stream being sent (game thread only).
DWORD beforeNow, beforeLastUpdate;
bool beforeCounted;

// Why a frame took the stock Sleep(1) instead of waiting.
enum Why { NoWorld, Off, NoSocket, TimeScale, Clients, DueSoon, SocketError, PacketWaiting, WhyCount };
const char* const WhyNames[WhyCount] = {"no server", "off", "no socket", "time scale", "clients", "due soon",
                                        "socket error", "packet waiting"};

struct Stats {
    DWORD frames, waits, waitUs, byPacket, yields[WhyCount], ticks, tickLateSum, tickLateMax, sends, sendLateSum, sendLateMax;
} stats;
DWORD statsAt, lastTickTime;
LARGE_INTEGER qpcFrequency;
// How long the stock Sleep(1) takes here (running average): ~15.6 ms on Windows, 1-3 ms under Wine.
// No wait for work is shorter; a wait a datagram ends sooner is backed off only on every 8th in a row.
double stockSleepMs = 1.0;

bool PrefOn(const char* name)
{
    const char* v = GetVariable(name);
    return !(v[0] == '0' || v[0] == 'f' || v[0] == 'F');   // unset = on
}

void ReadPrefs(bool worldReady)
{
    if (!*(DWORD*)ConsolePointer || GetTickCount() - prefsReadAt < 1000) return;
    prefsReadAt = GetTickCount();
    prefIdle = PrefOn("pref::serverIdleWait");
    prefOccupied = PrefOn("pref::serverOccupiedWait");
    fineSendClock = prefIdle && prefOccupied;
    const char* s = GetVariable("pref::serverWaitStats");
    prefStats = s[0] == '1' || s[0] == 't' || s[0] == 'T';
    if (worldReady && !consoleFreed)
    {
        const char* wc = GetVariable("WinConsoleEnabled");
        if (wc[0] == '0' || wc[0] == 'f' || wc[0] == 'F')
        {
            FreeConsole();       // close the unused console window (and idle conhost.exe under Wine)
            consoleFreed = true;
        }
    }
}

// ---- send timing --------------------------------------------------------------------------------

// GetTickCount's epoch at 1 ms resolution; wraps as GetTickCount does (overflow-safe at any QPC frequency).
DWORD FineTick()
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const ULONGLONG d = (ULONGLONG)(now.QuadPart - qpcBase);
    const ULONGLONG f = (ULONGLONG)qpcFrequency.QuadPart;
    return tickBase + (DWORD)((d / f) * 1000 + (d % f) * 1000 / f);
}

// checkPacketSend's clock (it calls this in place of GetTickCount; stdcall, keeps ebx, esi, edi, ebp).
DWORD WINAPI SendClock() { return fineSendClock ? FineTick() : GetTickCount(); }

DWORD Delay(const BYTE* s)
{
    DWORD delay = At<DWORD>(s, PsDelay);
    if (At<DWORD>(s, PsMode) == ReplyMode) delay += delay >> 1;
    return delay;
}

// ms until checkPacketSend could next send, given that it has just run with GetTickCount() >= now.
// NoTimer = only a datagram (ack, state change) or new content (a tick) can unlock it.
DWORD SendWait(const BYTE* s, DWORD now)
{
    BYTE* vc = At<BYTE*>(s, PsConnection);
    if (!vc || At<DWORD>(vc, VcState) != VcConnected || WindowFull(vc)) return NoTimer;
    if (SimClockSend && At<DWORD>(s, PsMode) != ServerMode) return 0;   // not modelled: stock yield
    const DWORD delay = Delay(s);
    if (!delay) return 0;
    if (1000 / delay < At<DWORD>(s, PsPacketSeq) - At<DWORD>(s, PsLastRecvd)) return NoTimer;
    if (At<BYTE>(s, PsNeedsReply)) return 0;
    long elapsed = (long)(now - At<DWORD>(s, PsLastUpdate));
    if (elapsed < 0) elapsed = 0;                // it just sent, a ms after now was read
    return (DWORD)elapsed < delay ? delay - (DWORD)elapsed : NoTimer;   // due but empty: wait for content
}

void __cdecl BeforeSend(const BYTE* s)
{
    beforeNow = SendClock();
    beforeLastUpdate = At<DWORD>(s, PsLastUpdate);
    // A clock-driven send (not a reply, not the first) can be late; count how late.
    beforeCounted = beforeLastUpdate != 1 && !At<BYTE>(s, PsNeedsReply);
}

void __cdecl AfterSend(const BYTE* s)
{
    const DWORD last = At<DWORD>(s, PsLastUpdate);
    if (last != beforeLastUpdate && beforeCounted)
    {
        const long late = (long)(last - beforeLastUpdate - Delay(s));
        if (late >= 0 && late < 1000)
        {
            stats.sends++;
            stats.sendLateSum += late;
            if ((DWORD)late > stats.sendLateMax) stats.sendLateMax = late;
        }
    }
    const DWORD wait = SendWait(s, beforeNow);
    if (wait < frameSendWait) frameSendWait = wait;
    frameStreams++;
}

// Replaces "call checkPacketSend" (eax = stream) in serverProcess's loop; keeps ebx, esi, edi, ebp.
__declspec(naked) void SendThunk()
{
    __asm {
        push eax
        call BeforeSend             // cdecl: eax, ecx, edx clobbered
        mov eax, [esp]
        mov ecx, 0x550d2c
        call ecx
        call AfterSend
        add esp, 4
        ret
    }
}

// ---- sockets --------------------------------------------------------------------------------------

// Learns each socket the game receives on. Inactive transports (such as IPX) poll recvfrom(0) every
// loop pass; returning WSAENOTSOCK directly avoids a kernel/wineserver round trip and keeps invalid
// handles out of the select() set.
int WINAPI RecvFromHook(SOCKET s, char* buf, int len, int flags, sockaddr* from, int* fromLen)
{
    if (s == 0 || s == INVALID_SOCKET)
    {
        WSASetLastError(WSAENOTSOCK);
        return SOCKET_ERROR;
    }
    const int received = realRecvFrom(s, buf, len, flags, from, fromLen);
    if (received >= 0 || WSAGetLastError() != WSAENOTSOCK)   // reading the error leaves it set
    {
        int i = 0;
        while (i < socketCount && sockets[i] != s) i++;
        if (i == socketCount && socketCount < _countof(sockets)) sockets[socketCount++] = s;
    }
    return received;
}

// ---- the wait ---------------------------------------------------------------------------------------

void Report()
{
    const DWORD now = GetTickCount();
    if (!statsAt) statsAt = now;
    if (now - statsAt < 10000) return;
    const double secs = (now - statsAt) / 1000.0;
    if (prefStats)
    {
        char why[200] = "";
        DWORD yields = 0;
        for (int i = 0; i < WhyCount; i++)
        {
            if (!stats.yields[i]) continue;
            yields += stats.yields[i];
            const size_t n = strlen(why);
            sprintf_s(why + n, sizeof why - n, "%s%s %.0f", n ? ", " : " (", WhyNames[i], stats.yields[i] / secs);
        }
        if (why[0]) strcat_s(why, ")");
        char line[500];
        sprintf_s(line,
            "echo(\"IdleWait %s: %.0f loops/s, waited %.0f ms/s, woke for a packet %.0f/s, Sleep(1) %.0f/s%s; "
            "tick late avg %.2f max %lu ms (%lu); send late avg %.2f max %lu ms (%lu)\");",
            !prefIdle ? "off" : frameStreams ? (prefOccupied ? "occupied" : "occupied, stock yield") : "empty",
            stats.frames / secs, stats.waitUs / 1000.0 / secs, stats.byPacket / secs, yields / secs, why,
            stats.ticks ? (double)stats.tickLateSum / stats.ticks : 0.0, stats.tickLateMax, stats.ticks,
            stats.sends ? (double)stats.sendLateSum / stats.sends : 0.0, stats.sendLateMax, stats.sends);
        Evaluate(line);
    }
    memset(&stats, 0, sizeof stats);
    statsAt = now;
}

void StockSleep(DWORD ms, Why why)
{
    stats.yields[why]++;
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    Sleep(ms);
    QueryPerformanceCounter(&b);
    const double took = (b.QuadPart - a.QuadPart) * 1000.0 / qpcFrequency.QuadPart;
    stockSleepMs += ((took < 16.0 ? took : 16.0) - stockSleepMs) / 16;   // a preempted sleep counts as 16 ms
}

void __stdcall WaitForWork(DWORD ms, BYTE* game)
{
    const DWORD sendWait = frameSendWait;
    const int streams = frameStreams;
    const bool worldReady = game && At<DWORD>(game, GameServerWorld);
    frameSendWait = NoTimer;
    stats.frames++;
    ReadPrefs(worldReady);
    Report();
    frameStreams = 0;

    if (!worldReady)
        return StockSleep(ms, NoWorld);
    if (!announced && *(DWORD*)ConsolePointer)
    {
        announced = true;
        Evaluate("echo(\"IdleWait v2: on\");");
    }
    // Tick lateness: how far this frame's start was past the tick it ran (serverProcess ticks once
    // frameStart reaches sg.currentTime + 32, and has just advanced sg.currentTime to it).
    if (TickTime != lastTickTime)
    {
        const long late = (long)((DWORD)(__int64)(At<double>(game, GameFrameStart) * 1000.0) - TickTime);
        if (lastTickTime && late >= 0 && late < 1000)
        {
            stats.ticks++;
            stats.tickLateSum += late;
            if ((DWORD)late > stats.tickLateMax) stats.tickLateMax = late;
        }
        lastTickTime = TickTime;
    }

    if (!prefIdle) return StockSleep(ms, Off);
    if (!socketCount) return StockSleep(ms, NoSocket);
    if (At<double>(game, GameTimeScale) != 1.0) return StockSleep(ms, TimeScale);
    if (streams && !prefOccupied) return StockSleep(ms, Clients);

    const double now = At<double>(game, GameTimeOffset) + Elapsed(game + GameTimer);
    const long untilTick = (long)(TickTime + 32 - (DWORD)(__int64)(now * 1000.0));
    DWORD wait = untilTick <= 0 ? 0 : untilTick > 32 ? 32 : (DWORD)untilTick;
    if (sendWait < wait) wait = sendWait;
    if (wait < stockSleepMs)
        return StockSleep(ms, DueSoon);               // due before stock's yield would end anyway

    fd_set readable;
    FD_ZERO(&readable);
    for (int i = 0; i < socketCount; i++) FD_SET(sockets[i], &readable);
    timeval timeout = {0, (long)wait * 1000};
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const int ready = select(0, &readable, NULL, NULL, &timeout);
    QueryPerformanceCounter(&t1);
    const DWORD waitedUs = (DWORD)((t1.QuadPart - t0.QuadPart) * 1000000 / qpcFrequency.QuadPart);
    stats.waits++;
    stats.waitUs += waitedUs;
    if (ready < 0)
    {
        socketCount = 0;                         // a socket closed: learned again from the next recvfrom
        return StockSleep(ms, SocketError);
    }
    if (ready > 0)
    {
        stats.byPacket++;
        if (waitedUs < stockSleepMs * 1000)
        {
            if (++fastWakes >= 8)
            {
                fastWakes = 0;
                StockSleep(ms, PacketWaiting);        // back off only under sustained floods
            }
        }
        else
            fastWakes = 0;
    }
    else
        fastWakes = 0;
}

// Replaces "push 1; call Sleep" at 0x4ebc5a: the 1 is still pushed; ebx is the main loop object.
__declspec(naked) void IdleThunk()
{
    __asm {
        push dword ptr [ebx + 0x10]     // SimGame*
        push dword ptr [esp + 8]        // the Sleep argument
        call WaitForWork
        ret 4
    }
}

// ---- activation ---------------------------------------------------------------------------------

bool InImage(DWORD at, DWORD size)
{
    BYTE* base = (BYTE*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    return (DWORD)base == 0x400000 && at >= 0x400000 && at + size <= 0x400000 + nt->OptionalHeader.SizeOfImage;
}

bool Same(DWORD at, const BYTE* bytes, DWORD size) { return InImage(at, size) && memcmp((void*)at, bytes, size) == 0; }

struct Saved { DWORD at; DWORD size; BYTE bytes[8]; };
Saved saved[8];
int savedCount;

bool Write(DWORD at, const void* bytes, DWORD size)
{
    DWORD old;
    if (savedCount == _countof(saved) || size > sizeof saved[0].bytes ||
        !VirtualProtect((void*)at, size, PAGE_EXECUTE_READWRITE, &old))
    {
        printf("IdleWait: cannot write at 0x%08lX.\n", at);
        return false;
    }
    Saved& s = saved[savedCount++];
    s.at = at; s.size = size; memcpy(s.bytes, (void*)at, size);
    memcpy((void*)at, bytes, size);
    VirtualProtect((void*)at, size, old, &old);
    return true;
}

void Rollback()
{
    while (savedCount)
    {
        Saved& s = saved[--savedCount];
        DWORD old;
        if (VirtualProtect((void*)s.at, s.size, PAGE_EXECUTE_READWRITE, &old))
        {
            memcpy((void*)s.at, s.bytes, s.size);
            VirtualProtect((void*)s.at, s.size, old, &old);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
}

bool Call(DWORD at, void* target)
{
    BYTE code[5] = {0xe8};
    const DWORD rel = (DWORD)target - (at + 5);
    memcpy(code + 1, &rel, 4);
    return Write(at, code, sizeof code);
}

bool Activate()
{
    for (const Check& c : Checks)
        if (!Same(c.at, c.bytes, c.size))
        {
            printf("IdleWait: %s differs at 0x%08lX; not the stock 1.11 Tribes.exe.\n", c.name, c.at);
            return false;
        }
    if (!*(DWORD*)RecvFromSlot)
    {
        printf("IdleWait: recvfrom is not imported yet.\n");
        return false;
    }
    QueryPerformanceFrequency(&qpcFrequency);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    qpcBase = now.QuadPart;
    tickBase = GetTickCount();
    fineSendClock = true;                        // the prefs' defaults, until ReadPrefs runs
    for (int i = 0; i < 4; i++) { Sleep(1); }    // stockSleepMs: what Sleep(1) costs on this system
    LARGE_INTEGER after;
    QueryPerformanceCounter(&after);
    stockSleepMs = (after.QuadPart - now.QuadPart) * 1000.0 / qpcFrequency.QuadPart / 4;
    if (stockSleepMs > 16.0) stockSleepMs = 16.0;
    realRecvFrom = *(RecvFromFn*)RecvFromSlot;
    const DWORD hook = (DWORD)&RecvFromHook;
    BYTE idle[7] = {0x6a, 0x01};                 // push 1; call IdleThunk
    const DWORD rel = (DWORD)&IdleThunk - (IdleSleepCall + 5);
    idle[2] = 0xe8; memcpy(idle + 3, &rel, 4);
    if (!Write(RecvFromSlot, &hook, 4) || !Call(SendClockCall, &SendClock) || !Call(SendCall, &SendThunk) ||
        !Write(IdleSleepCall - 2, idle, sizeof idle))
    {
        Rollback();
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    HMODULE self = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       (LPCSTR)&IdleThunk, &self);
    printf("IdleWait loaded: the server waits for the next tick, send or packet instead of Sleep(1).\n");
    return true;
}

// mem.dll's plugin object: vtable[0] is a thiscall bool activate(); [+8] must be the double 4.0;
// [+0x10]/[+0x14] the name; [+0x1c] bit 1 = load on a server.
class IdleWaitPlugin
{
public:
    virtual bool Activate() { return ::Activate(); }
    virtual ~IdleWaitPlugin() {}

    double interfaceVersion = 4.0;
    const char* name = "IdleWait";
    const char* name2 = "IdleWait";
    const char* version = "1";
    int flags = 1;
    bool active = false;
};

static_assert(sizeof(void*) == 4, "Build IdleWait as 32-bit.");
static_assert(offsetof(IdleWaitPlugin, interfaceVersion) == 8 && offsetof(IdleWaitPlugin, name) == 0x10 &&
              offsetof(IdleWaitPlugin, flags) == 0x1c, "mem.dll plugin layout");

IdleWaitPlugin* plugin;

} // namespace

extern "C" __declspec(dllexport) IdleWaitPlugin* getPlugin()
{
    if (!plugin) plugin = new IdleWaitPlugin;
    return plugin;
}
