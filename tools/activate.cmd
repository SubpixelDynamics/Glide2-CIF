@echo off
rem Point CIFVSDIR at this directory and VC6ROOT at the VC6 SP6 installation.
if not exist "%VC6ROOT%\VC98\Bin\cl.exe" (
  echo Set VC6ROOT to the directory containing VC98 and Common.
  exit /b 1
)
set "PATH=%VC6ROOT%\VC98\Bin;%VC6ROOT%\Common\MSDev98\Bin;%PATH%"
set "INCLUDE=%VC6ROOT%\VC98\Include"
set "LIB=%VC6ROOT%\VC98\Lib"
exit /b 0
