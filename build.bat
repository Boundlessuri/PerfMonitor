@echo off
setlocal
set VCVARS=C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars64.bat
call "%VCVARS%" >nul 2>&1
if errorlevel 1 ( echo FAILED: vcvars64.bat & exit /b 1 )
set ROOT=%~dp0
set OUT=%ROOT%build
if not exist "%OUT%" mkdir "%OUT%"
echo Compiling...
cl /nologo /std:c++17 /EHsc /O2 /MT /W3 /DUNICODE /D_UNICODE /utf-8 ^
   /Fo"%OUT%\\" /Fe"%OUT%\PerfMonitor.exe" ^
   "%ROOT%src\main.cpp" "%ROOT%src\uprof.cpp" "%ROOT%src\frames.cpp" "%ROOT%src\sysmon.cpp" ^
   /link /MANIFEST:EMBED /MANIFESTINPUT:"%ROOT%res\app.manifest" ^
   /MANIFESTUAC:NO ^
   /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib ole32.lib shlwapi.lib comctl32.lib advapi32.lib pdh.lib dwmapi.lib comdlg32.lib msimg32.lib userenv.lib
if errorlevel 1 ( echo BUILD FAILED & exit /b 1 )
echo BUILD OK -^> %OUT%\PerfMonitor.exe
exit /b 0