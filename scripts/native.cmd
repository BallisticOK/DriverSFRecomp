@echo off
setlocal
cd /d "%~dp0.."
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
if defined VCToolsInstallDir goto tools
if defined DRIVERSF_VCVARS goto activate
if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" for /f "usebackq delims=" %%I in (`vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "DRIVERSF_VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
if not defined DRIVERSF_VCVARS set "DRIVERSF_VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
:activate
if not exist "%DRIVERSF_VCVARS%" (
    echo Visual Studio x64 C++ tools not found. Set DRIVERSF_VCVARS to the installed vcvars64.bat.
    exit /b 1
)
call "%DRIVERSF_VCVARS%"
if errorlevel 1 exit /b %errorlevel%
:tools
if not defined DRIVERSF_LLVM_BIN set "DRIVERSF_LLVM_BIN=%ProgramFiles%\LLVM\bin"
set "PATH=%DRIVERSF_LLVM_BIN%;%LOCALAPPDATA%\Microsoft\WinGet\Links;%PATH%"
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File scripts\recomp.ps1 %*
exit /b %errorlevel%
