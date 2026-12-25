@echo off
setlocal
call "%~dp0..\build.bat" || exit /b 1
set "OUT=%~dp0build"
if not exist "%OUT%" mkdir "%OUT%"
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" (
  echo .NET Framework C# compiler not found
  exit /b 1
)
"%CSC%" /nologo /optimize+ /target:exe /platform:anycpu /reference:System.dll /reference:System.Windows.Forms.dll /out:"%OUT%\SerialKeyboardBridgeTests.exe" "%~dp0..\HidBridge.cs" "%~dp0..\WindowsKeyboard.cs" "%~dp0SerialKeyboardBridgeTests.cs" || exit /b 1
"%OUT%\SerialKeyboardBridgeTests.exe" %* || exit /b 1
"%~dp0..\build\SerialKeyboardBridge.exe" --dry-run --replay "%~dp0events.sample" || exit /b 1
