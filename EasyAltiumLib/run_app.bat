@echo off
cd /d "%~dp0"
if exist "%LOCALAPPDATA%\Programs\Python\Python310\pythonw.exe" (
    start "EasyAltiumLib" "%LOCALAPPDATA%\Programs\Python\Python310\pythonw.exe" app.py
    exit /b
)
where py >nul 2>nul
if %errorlevel%==0 (
    start "EasyAltiumLib" py -3 app.py
    exit /b
)
start "EasyAltiumLib" pythonw app.py
