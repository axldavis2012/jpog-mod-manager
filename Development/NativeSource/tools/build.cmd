@echo off
setlocal
if not defined VCToolsInstallDir (
  for /f "usebackq delims=" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%v\VC\Auxiliary\Build\vcvars32.bat" >nul
)
where /q cl.exe
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
cl /nologo /O2 /MT /W4 /c vendor\minhook-1.3.4\src\buffer.c vendor\minhook-1.3.4\src\hook.c vendor\minhook-1.3.4\src\trampoline.c vendor\minhook-1.3.4\src\hde\hde32.c /Fo:build\
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MT /W4 /LD tools.cpp /Fo:build\tools.obj /link /DEF:tools.def /OUT:build\JPOGTools.dll build\buffer.obj build\hook.obj build\trampoline.obj build\hde32.obj user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MT /W4 tests.cpp /Fo:build\tests.obj /Fe:build\tools-tests.exe /link build\buffer.obj build\hook.obj build\trampoline.obj build\hde32.obj user32.lib
if errorlevel 1 exit /b 1
build\tools-tests.exe

