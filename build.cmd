@echo off
call "%~dp0native.cmd" --build-only
exit /b %errorlevel%
