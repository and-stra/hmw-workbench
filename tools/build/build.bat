@echo off
rem HMW workbench build: regenerate the Visual Studio 2022 solution and build Release x64.
rem
rem   tools\build\build.bat [-log <file>]
rem
rem Steps: generate.bat (submodules + tools\premake5 vs2022), then MSBuild on
rem build\hmw-workbench.sln. MSBuild is located with vswhere (Visual Studio 2022
rem Build Tools / Community / Professional / Enterprise); no VS path is hardcoded.
rem The binary is build\bin\Release\hmw-workbench.exe, the log build.log in the repo root.
setlocal
set ROOT=%~dp0..\..
set LOG=%ROOT%\build.log

if /i "%~1"=="-log" set LOG=%~2

echo ==== HMW workbench build %date% %time% ==== > "%LOG%"
cd /d "%ROOT%" || goto :fail

set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
if not exist "%VSWHERE%" set VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe
if not exist "%VSWHERE%" (echo vswhere.exe not found: install Visual Studio 2022 Build Tools >> "%LOG%" & goto :fail)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VSPATH=%%i
if not defined VSPATH (echo no Visual Studio with the C++ tools found >> "%LOG%" & goto :fail)
set MSBUILD=%VSPATH%\MSBuild\Current\Bin\MSBuild.exe
if not exist "%MSBUILD%" (echo MSBuild.exe not found under "%VSPATH%" >> "%LOG%" & goto :fail)

echo [1/2] generate (premake vs2022) >> "%LOG%"
rem The machine PATH has a stray quote in the dotnet entry ("C:\Program Files\dotnet""),
rem which makes cmd.exe swallow the next entry - Git. Fall back to the default install.
git --version >nul 2>nul
if errorlevel 1 if exist "%ProgramFiles%\Git\cmd\git.exe" set PATH=%ProgramFiles%\Git\cmd;%PATH%
git --version >nul 2>nul
if errorlevel 1 (echo git not found on PATH (needed by generate.bat) >> "%LOG%" & goto :fail)
call "%ROOT%\generate.bat" >> "%LOG%" 2>&1 || goto :fail

echo [2/2] msbuild Release x64 >> "%LOG%"
"%MSBUILD%" "%ROOT%\build\hmw-workbench.sln" /m /p:Configuration=Release /p:Platform=x64 /v:minimal /nologo >> "%LOG%" 2>&1 || goto :fail

echo BUILD OK >> "%LOG%"
echo BUILD OK - %CD%\build\bin\Release\hmw-workbench.exe
exit /b 0

:fail
echo BUILD FAILED >> "%LOG%"
echo BUILD FAILED - see %LOG%
exit /b 1
