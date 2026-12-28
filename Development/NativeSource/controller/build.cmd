@echo off
setlocal
if not defined VCToolsInstallDir (
  for /f "usebackq delims=" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%v\VC\Auxiliary\Build\vcvars32.bat" >nul
)
where /q cl.exe
if errorlevel 1 exit /b 1
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
cl /nologo /std:c++17 /EHsc /W4 /O2 /MT /LD controller.cpp /Fo:build\controller.obj /link /DEF:dinput8.def /OUT:build\dinput8.dll user32.lib dxguid.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /O2 /MT tests.cpp /Fo:build\tests.obj /Fe:build\controller-tests.exe /link user32.lib dinput8.lib dxguid.lib
if errorlevel 1 exit /b 1
build\controller-tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /O2 /MT tests_hooks.cpp /Fo:build\tests_hooks.obj /Fe:build\integration-tests.exe /link user32.lib dinput8.lib dxguid.lib
if errorlevel 1 exit /b 1
build\integration-tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /O2 /MT tests_context.cpp /Fo:build\tests_context.obj /Fe:build\context-tests.exe /link user32.lib
if errorlevel 1 exit /b 1
if not "%~1"=="" build\context-tests.exe %*

