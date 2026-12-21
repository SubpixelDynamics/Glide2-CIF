@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not defined CIFVSDIR set "CIFVSDIR=%CD%\..\VC6-SP6"
call "%CIFVSDIR%\activate.cmd" || goto fail
python -B tools\package.py %* || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
