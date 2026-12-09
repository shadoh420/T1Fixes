@echo off
rem Builds SkiFix140.dll, StarFix140.dll, ItemFix140.dll, LightFix140.dll and T1Fixes140.dll (32-bit, static CRT)
rem with the newest installed Visual Studio C++ tools.
setlocal EnableDelayedExpansion
set "VS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
rem Delayed expansion keeps the ")" of "(x86)" from closing the for.
for /f "usebackq delims=" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS (echo Visual Studio C++ tools not found. & exit /b 1)
set "PATH=!PATH!;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
cd /d "%~dp0"
cl /nologo /O2 /MT /W4 /EHsc /LD SkiFix140.cpp /link /OUT:SkiFix140.dll || exit /b 1
del /q SkiFix140.obj SkiFix140.exp SkiFix140.lib 2>nul
echo Built %~dp0SkiFix140.dll
cl /nologo /O2 /MT /W4 /EHsc /LD StarFix140.cpp /link /OUT:StarFix140.dll || exit /b 1
del /q StarFix140.obj StarFix140.exp StarFix140.lib 2>nul
echo Built %~dp0StarFix140.dll
cl /nologo /O2 /MT /W4 /EHsc /LD ItemFix140.cpp /link /OUT:ItemFix140.dll || exit /b 1
del /q ItemFix140.obj ItemFix140.exp ItemFix140.lib 2>nul
echo Built %~dp0ItemFix140.dll
cl /nologo /O2 /MT /W4 /EHsc /LD LightFix140.cpp /link /OUT:LightFix140.dll || exit /b 1
del /q LightFix140.obj LightFix140.exp LightFix140.lib 2>nul
echo Built %~dp0LightFix140.dll

rem T1Fixes140.dll: SkiFix140, StarFix140, ItemFix140, LightFix140, HiResHud, DamageScale and HudKit in one DLL.
rem Each plugin's source is compiled unchanged, with its DllMain renamed.
set "HK=..\hud\plugin\HudKit"
set "CF=/nologo /O2 /MT /EHsc /c"
if exist obj rmdir /s /q obj
mkdir obj
cl %CF% /W4 /DDllMain=SkiFix140_DllMain SkiFix140.cpp /Foobj\SkiFix140.obj || exit /b 1
cl %CF% /W4 /DDllMain=StarFix140_DllMain StarFix140.cpp /Foobj\StarFix140.obj || exit /b 1
cl %CF% /W4 /DDllMain=ItemFix140_DllMain ItemFix140.cpp /Foobj\ItemFix140.obj || exit /b 1
cl %CF% /W4 /DDllMain=LightFix140_DllMain LightFix140.cpp /Foobj\LightFix140.obj || exit /b 1
cl %CF% /DDllMain=HiResHud_DllMain ..\hires\HiResHud\HiResHud.cpp /Foobj\HiResHud.obj || exit /b 1
cl %CF% /DDllMain=DamageScale_DllMain ..\hires\DamageScale\DamageScale.cpp /Foobj\DamageScale.obj || exit /b 1
cl %CF% /I%HK% /DDllMain=HudKit_DllMain %HK%\dllmain.cpp /Foobj\HudKit_dllmain.obj || exit /b 1
cl %CF% /I%HK% %HK%\delayed.cpp %HK%\hudkit.cpp %HK%\plugin.cpp %HK%\sprites.cpp %HK%\tribes_140.cpp /Foobj\ || exit /b 1
cl %CF% /W4 T1Fixes140.cpp /Foobj\T1Fixes140.obj || exit /b 1
link /nologo /DLL /OUT:T1Fixes140.dll obj\*.obj opengl32.lib user32.lib || exit /b 1
rmdir /s /q obj
del /q T1Fixes140.exp T1Fixes140.lib 2>nul
echo Built %~dp0T1Fixes140.dll
