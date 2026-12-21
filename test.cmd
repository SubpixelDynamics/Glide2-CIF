@echo off
setlocal
cd /d "%~dp0" || exit /b 1
python -B tests\profile_test.py || exit /b 1
call native.cmd || exit /b 1
exit /b 0
