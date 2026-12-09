@echo off
rem Builds SkiFix.dll, IdleWait.dll, ConsolePoll.dll and AimLag.dll (32-bit, static CRT) with the newest installed Visual Studio C++ tools.
setlocal EnableDelayedExpansion
set "VS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
rem Delayed expansion keeps the ")" of "(x86)" from closing the for.
for /f "usebackq delims=" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS (echo Visual Studio C++ tools not found. & exit /b 1)
set "PATH=!PATH!;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
cd /d "%~dp0"
cl /nologo /O2 /MT /W4 /EHsc /LD SkiFix.cpp /link /OUT:SkiFix.dll || exit /b 1
cl /nologo /O2 /MT /W4 /EHsc /LD IdleWait.cpp /link /OUT:IdleWait.dll || exit /b 1
cl /nologo /O2 /MT /W4 /EHsc /LD ConsolePoll.cpp /link /OUT:ConsolePoll.dll || exit /b 1
cl /nologo /O2 /MT /W4 /EHsc /LD AimLag.cpp /link /OUT:AimLag.dll || exit /b 1
del /q SkiFix.obj SkiFix.exp SkiFix.lib IdleWait.obj IdleWait.exp IdleWait.lib ConsolePoll.obj ConsolePoll.exp ConsolePoll.lib AimLag.obj AimLag.exp AimLag.lib 2>nul
echo Built %~dp0SkiFix.dll, %~dp0IdleWait.dll, %~dp0ConsolePoll.dll and %~dp0AimLag.dll
