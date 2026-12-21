@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined UVQCONV set "UVQCONV=%CD%\..\UVQConv"
if not exist build mkdir build
python -B tools\encoder.py "%UVQCONV%\Src\UVQConv.cpp" || goto fail
if /i "%~1"=="--host" (
  set "FLAGS=/EHsc /D_CRT_SECURE_NO_WARNINGS"
  set "LINKFLAGS="
) else (
  if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
  call :activate || goto fail
  set "FLAGS=/GX /G5"
  set "LINKFLAGS=/subsystem:console,4.0"
)
cl /nologo /O2 /MT %FLAGS% /Ibuild tools\vqencode.cpp /Fobuild\NFS2VQ.obj /Febuild\NFS2VQ.exe /link %LINKFLAGS% || goto fail
popd
exit /b 0
:activate
call "%CIFVSDIR%\activate.cmd"
exit /b %errorlevel%
:fail
popd
exit /b 1
