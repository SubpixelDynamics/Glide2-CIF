@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
call "%CIFVSDIR%\activate.cmd" || goto fail
if not exist build\player mkdir build\player
python -B tools\generate.py || goto fail
pushd build\player || goto fail
cl /nologo /O2 /MT /G5 /W3 /WX /I.. %* ..\..\tests\player.c user32.lib /link /out:player.exe /subsystem:windows,4.0 /incremental:no || goto inner
popd
popd
exit /b 0
:inner
popd
:fail
popd
exit /b 1
