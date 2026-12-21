@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
call "%CIFVSDIR%\activate.cmd" || goto fail
if not exist build mkdir build
python -B tools\generate.py || goto fail
pushd build || goto fail
cl /nologo /W3 /WX /O2 /MT /G5 /LD /I. ..\src\proxy.c /link /out:GLIDE2X.DLL /subsystem:windows,4.0 /machine:ix86 /incremental:no /opt:ref || goto innerfail
popd
popd
exit /b 0
:innerfail
popd
:fail
popd
exit /b 1
