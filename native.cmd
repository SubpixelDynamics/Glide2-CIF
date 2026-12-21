@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
if not defined CIFCORE set "CIFCORE=%CD%\..\CIFCore"
if not defined CIFSDK set "CIFSDK=%CD%\..\ATI-SDK\include"
if not exist "%CIFCORE%\include\cifcore.h" (
  echo Set CIFCORE to the extracted CIFCore release or source directory.
  goto fail
)
if exist "%CIFCORE%\build.cmd" (
  call "%CIFCORE%\build.cmd" || goto fail
) else if not exist "%CIFCORE%\build\CIFCore_MT.lib" (
  echo Missing CIFCore_MT.lib. Extract the complete CIFCore x86 ZIP.
  goto fail
)
call "%CIFVSDIR%\activate.cmd" || goto fail
if not exist build\native mkdir build\native
python -B tools\generate.py || goto fail
pushd build\native || goto fail
set OPT=/nologo /O2 /MT /G5 /W3 /WX /I.. /I"%CIFCORE%\include"
cl %OPT% /LD ..\..\src\native.c "%CIFCORE%\build\CIFCore_MT.lib" user32.lib version.lib /link /out:GLIDE2X.DLL /subsystem:windows,4.0 /incremental:no || goto inner
if /i "%~1"=="--build-only" goto success
cl %OPT% ..\..\tests\native_test.c "%CIFCORE%\build\CIFCore_MT.lib" user32.lib /link /out:native_test.exe || goto inner
native_test.exe || goto inner
if not exist "%CIFCORE%\build.cmd" (
  echo Using prebuilt CIFCore. Driver tests require CIFCore source.
  goto success
)
set OPT=%OPT% /DCIF_MOCK_GLIDE /I"%CIFCORE%\tests" /I"%CIFSDK%"
if not exist "%CIFCORE%\tests\mock.c" (
  echo Driver tests require CIFCore with the shared mock. Use native.cmd --build-only to build the DLL.
  goto inner
)
rem VC6 LINK splits /def paths containing spaces even with quotes.
copy /y "%CIFCORE%\tests\mock.def" mock.def >nul || goto inner
cl %OPT% /LD "%CIFCORE%\tests\mock.c" user32.lib /link /def:mock.def /out:mockdrivers.dll || goto inner
cl %OPT% /DCIF_TEST_DRIVERS ..\..\tests\backend.c "%CIFCORE%\src\device.c" "%CIFCORE%\src\vqt.c" user32.lib version.lib /link /out:backend.exe || goto inner
backend.exe || goto inner
:success
popd
popd
exit /b 0
:inner
popd
:fail
popd
exit /b 1
