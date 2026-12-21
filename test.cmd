@echo off
setlocal
pushd "%~dp0" || exit /b 1
call build.cmd || goto fail
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
call "%CIFVSDIR%\activate.cmd" || goto fail
if not exist build\test mkdir build\test
pushd build\test || goto fail
cl /nologo /W3 /WX /O2 /MT /G5 /I.. /LD ..\..\tests\mock.c /link /out:mock.dll /incremental:no || goto innerfail
cl /nologo /W3 /WX /O2 /MT /G5 /I.. ..\..\tests\check.c /link /out:check.exe /incremental:no || goto innerfail
cl /nologo /W3 /WX /O2 /MT /G5 /I.. /LD /DTRACE_LIMIT=2048 ..\..\src\proxy.c /link /out:limited.dll /incremental:no || goto innerfail
popd
python -B tests\profile_test.py || goto fail
python -B tests\verify.py %* || goto fail
popd
exit /b 0
:innerfail
popd
:fail
popd
exit /b 1
