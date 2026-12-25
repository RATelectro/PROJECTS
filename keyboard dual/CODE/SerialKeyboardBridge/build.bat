@echo off
setlocal
set "OUT=%~dp0build"
if not exist "%OUT%" mkdir "%OUT%"
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" (
  echo .NET Framework C# compiler not found
  exit /b 1
)
"%CSC%" /nologo /optimize+ /target:exe /platform:anycpu /reference:System.dll /out:"%OUT%\SerialKeyboardBridge.exe" "%~dp0Program.cs" "%~dp0HidBridge.cs" "%~dp0WindowsKeyboard.cs"
