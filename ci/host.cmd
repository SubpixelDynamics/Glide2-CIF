@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" || exit /b 1
for /f "usebackq tokens=*" %%V in (`vswhere.exe -latest -version "[17.0,18.0)" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
popd
call "%VSROOT%\VC\Auxiliary\Build\vcvarsall.bat" x86 || exit /b 1
if not exist build mkdir build
if not defined CIFCORE set "CIFCORE=%CD%\..\CIFCore"
python -B tools\generate.py || exit /b 1
if not exist build\test mkdir build\test
pushd build\test || exit /b 1
set OPT=/nologo /W3 /WX /O2 /MT /I.. /I"%CIFCORE%\include" /D_CRT_SECURE_NO_WARNINGS
cl %OPT% /LD ..\..\src\proxy.c /link /out:..\GLIDE2X.DLL /incremental:no || exit /b 1
cl %OPT% /LD ..\..\tests\mock.c /link /out:mock.dll /incremental:no || exit /b 1
cl %OPT% ..\..\tests\check.c /link /out:check.exe /incremental:no || exit /b 1
cl %OPT% /LD /DTRACE_LIMIT=2048 ..\..\src\proxy.c /link /out:limited.dll /incremental:no || exit /b 1
cl %OPT% /DCIF_HOST_TEST ..\..\tests\native_test.c user32.lib /link /out:native_test.exe || exit /b 1
native_test.exe || exit /b 1
popd
python -B tests\profile_test.py || exit /b 1
python -B tests\verify.py || exit /b 1
exit /b 0
