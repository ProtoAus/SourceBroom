@echo off
rem Builds SourceBroom on Windows. README.md says what to install first.
rem To use your own Qt (6.8 or newer, MSVC 64-bit), set QT_ROOT_DIR to its folder.
setlocal
cd /d "%~dp0"

set QT_VERSION=6.10.3
set AQT_VERSION=3.3.0
set AQT_SHA256=4f74d4c95c464d238d7e17ec2d9b7f22a7c333f0f5270a62584e2b47fc765150
set PANDOC_VERSION=3.15
set PANDOC_SHA256=e2a4ef90759932b574f4e4afcf624b7f8b9b14cbba8744e86266a9096d351247

where git >nul 2>nul
if errorlevel 1 (
  echo Git is missing. Install it with the command in README.md, then open a new terminal.
  goto failed
)

rem Visual Studio brings the compiler, CMake and Ninja.
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
set VS=
for /f "usebackq delims=" %%i in (`vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do set "VS=%%i"
if not defined VS (
  echo The Visual Studio C++ tools are missing. Install them with the command in README.md.
  goto failed
)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 goto failed

if not exist .deps mkdir .deps

where pandoc >nul 2>nul
if not errorlevel 1 goto have_pandoc
set "PATH=%CD%\.deps\pandoc-%PANDOC_VERSION%;%PATH%"
if exist ".deps\pandoc-%PANDOC_VERSION%\pandoc.exe" goto have_pandoc
call :download pandoc.zip https://github.com/jgm/pandoc/releases/download/%PANDOC_VERSION%/pandoc-%PANDOC_VERSION%-windows-x86_64.zip %PANDOC_SHA256%
if errorlevel 1 goto failed
"%SystemRoot%\System32\tar.exe" -xf .deps\pandoc.zip -C .deps
if errorlevel 1 goto failed
:have_pandoc

if defined QT_ROOT_DIR goto have_qt
set "QT_ROOT_DIR=%CD%\.deps\qt\%QT_VERSION%\msvc2022_64"
if exist "%QT_ROOT_DIR%\.complete" goto have_qt
echo Downloading Qt %QT_VERSION% into .deps (needed once)...
call :download aqt.exe https://github.com/miurahr/aqtinstall/releases/download/v%AQT_VERSION%/aqt.exe %AQT_SHA256%
if errorlevel 1 goto failed
cd .deps
aqt.exe install-qt windows desktop %QT_VERSION% win64_msvc2022_64 --outputdir qt
if errorlevel 1 goto failed
cd ..
type nul > "%QT_ROOT_DIR%\.complete"
:have_qt

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=%QT_ROOT_DIR%"
if errorlevel 1 goto failed
cmake --build build --target TrenchBroom --parallel
if errorlevel 1 goto failed

echo.
echo SourceBroom is ready. Start it with:
echo   build\app\TrenchBroom\SourceBroom.exe
exit /b 0

:failed
echo.
echo The build failed. The reason is above.
exit /b 1

rem download FILE URL SHA256
:download
"%SystemRoot%\System32\curl.exe" -fL --retry 3 -o ".deps\%~1" "%~2"
if errorlevel 1 exit /b 1
certutil -hashfile ".deps\%~1" SHA256 | findstr /i /c:"%~3" >nul
if not errorlevel 1 exit /b 0
echo The download %~1 is damaged. Run build.bat again.
del ".deps\%~1"
exit /b 1
