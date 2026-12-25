@echo off
if not exist "%~dp0build\SerialKeyboardBridge.exe" call "%~dp0build.bat" || exit /b 1
"%~dp0build\SerialKeyboardBridge.exe" %*
