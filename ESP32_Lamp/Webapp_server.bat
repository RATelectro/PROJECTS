@echo off
setlocal
cd /d "%~dp0"

if not defined PORT set "PORT=8000"
set "URL=http://127.0.0.1:%PORT%"
set "PYTHON_CMD="

where python >nul 2>nul
if not errorlevel 1 set "PYTHON_CMD=python"
if not defined PYTHON_CMD (
    where py >nul 2>nul
    if not errorlevel 1 set "PYTHON_CMD=py -3"
)

if not defined PYTHON_CMD (
    echo Python 3 was not found. Install Python or add it to PATH.
    pause
    exit /b 1
)

netstat -ano -p tcp | findstr /R /C:":%PORT% .*LISTENING" >nul
if errorlevel 1 goto start_server

echo Using the existing server at %URL%.
goto open_browser

:start_server
echo Starting Lamp Mesh server at %URL%.
start "Lamp Mesh Server" /min cmd /k "cd /d "%~dp0" && %PYTHON_CMD% -m http.server %PORT% --bind 127.0.0.1 --directory webapp"
timeout /t 1 /nobreak >nul

:open_browser
set "CHROME_EXE="
if exist "%ProgramFiles%\Google\Chrome\Application\chrome.exe" set "CHROME_EXE=%ProgramFiles%\Google\Chrome\Application\chrome.exe"
if not defined CHROME_EXE if exist "%ProgramFiles(x86)%\Google\Chrome\Application\chrome.exe" set "CHROME_EXE=%ProgramFiles(x86)%\Google\Chrome\Application\chrome.exe"
if not defined CHROME_EXE if exist "%LocalAppData%\Google\Chrome\Application\chrome.exe" set "CHROME_EXE=%LocalAppData%\Google\Chrome\Application\chrome.exe"

if defined CHROME_EXE (
    start "" "%CHROME_EXE%" --new-window "%URL%"
) else (
    echo Chrome was not found in the standard locations. Opening the default browser.
    start "" "%URL%"
)

endlocal
