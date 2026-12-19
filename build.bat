@echo off
chcp 65001 >nul
setlocal
set VCVARS=
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS ( echo FAILED: vcvars64.bat & exit /b 1 )
call "%VCVARS%" >nul 2>&1
if errorlevel 1 ( echo FAILED: vcvars64.bat & exit /b 1 )
set ROOT=%~dp0
set OUT=%ROOT%build
if not exist "%OUT%" mkdir "%OUT%"
rc /nologo /c 65001 /fo "%OUT%\app.res" "%ROOT%res\app.rc"
if errorlevel 1 ( echo BUILD FAILED (rc) & exit /b 1 )
echo Compiling...
cl /nologo /std:c++17 /EHsc /O2 /MT /W3 /DUNICODE /D_UNICODE /utf-8 ^
   /Fo"%OUT%\\" /Fe"%OUT%\男娘绒布球生命体征检测器.exe" ^
   "%ROOT%src\main.cpp" "%ROOT%src\uprof.cpp" "%ROOT%src\frames.cpp" "%ROOT%src\sysmon.cpp" ^
   "%OUT%\app.res" ^
   /link /MANIFEST:EMBED /MANIFESTINPUT:"%ROOT%res\app.manifest" ^
   /MANIFESTUAC:NO ^
   /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib ole32.lib shlwapi.lib comctl32.lib advapi32.lib pdh.lib dwmapi.lib comdlg32.lib msimg32.lib userenv.lib
if errorlevel 1 ( echo BUILD FAILED & exit /b 1 )
echo BUILD OK -^> %OUT%\男娘绒布球生命体征检测器.exe
exit /b 0