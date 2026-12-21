@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined UVQCONV set "UVQCONV=%CD%\..\UVQConv"
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x86" call "%UVQCONV%\ci\vs2022.cmd" x86 || goto fail
if not exist build mkdir build
cl /nologo /std:c++17 /O2 /MT /EHsc /D_CRT_SECURE_NO_WARNINGS /I"%UVQCONV%\Src" tools\vqencode.cpp /Fobuild\NFS2VQ.obj /Febuild\NFS2VQ.exe || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
