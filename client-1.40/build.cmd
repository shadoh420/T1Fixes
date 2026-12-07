@echo off
rem Builds SkiFix140.dll and StarFix140.dll (32-bit, static CRT) with the newest installed Visual Studio C++ tools.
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
