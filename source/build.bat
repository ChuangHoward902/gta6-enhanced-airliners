@echo off
rem Builds EnhancedAirliners.asi (build.bat lab: the test build with commands from mods\PlaneCrash.run)
cd /d "%~dp0"
where cl >nul 2>&1 && goto have
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
:have
if not exist build mkdir build
set "D=" & set "OUT=build\EnhancedAirliners.asi"
if "%1"=="lab" set "D=/DLAB" & set "OUT=build\PlaneCrash-lab.asi"
lib /nologo /machine:x64 /def:sdk\ViceHook.def /out:build\ViceHook.lib >nul
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS %D% /Isdk\inc /Fobuild\ main.cpp /link build\ViceHook.lib user32.lib /OUT:%OUT% || exit /b 1
echo built %OUT%
