@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not defined CIFVSDIR exit /b 1
if not defined CIFCORE exit /b 1
python "%CIFVSDIR%\ci\verify.py" || exit /b 1
if exist "%CIFCORE%\build.cmd" (
  if not defined CIFSDK exit /b 1
  python "%CIFSDK%\..\ci\verify.py" || exit /b 1
)
call test.cmd || exit /b 1
call vq.cmd || exit /b 1
python -B tests\vq_test.py || exit /b 1
call package.cmd --with-converter || exit /b 1
exit /b 0
