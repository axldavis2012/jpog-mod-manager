@echo off
setlocal
if not defined VCToolsInstallDir (
  for /f "usebackq delims=" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%v\VC\Auxiliary\Build\vcvars32.bat" >nul
)
where /q cl.exe
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
cl /nologo /std:c++17 /EHsc /O2 /MT /W4 ticket-pricing-tests.cpp /Fo:build\ticket-tests.obj /Fe:build\ticket-pricing-tests.exe
if errorlevel 1 exit /b 1
build\ticket-pricing-tests.exe
