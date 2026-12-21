@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
if not defined CIFCORE set "CIFCORE=%CD%\..\CIFCore"
call native.cmd --build-only || goto fail
call "%CIFVSDIR%\activate.cmd" || goto fail
if not exist build\packets mkdir build\packets
pushd build\packets || goto fail
set OPT=/nologo /O2 /MT /G5 /W3 /WX /I.. /I"%CIFCORE%\include"
cl %OPT% /LD ..\..\tests\reference.c user32.lib /link /out:GLIDE2X.DLL /subsystem:windows,4.0 /incremental:no || goto inner
cl %OPT% /DREPLAY_MOVING %* ..\..\tests\replay.c "%CIFCORE%\build\CIFCore_MT.lib" user32.lib version.lib /link /out:replay.exe /subsystem:windows,4.0 /incremental:no || goto inner
popd
call player.cmd %* || goto fail
popd
exit /b 0
:inner
popd
:fail
popd
exit /b 1
