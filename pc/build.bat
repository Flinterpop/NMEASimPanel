@echo off
REM Build nmeagen.exe: the panel's NMEA sentences from a PC, on the PC's UTC clock.
REM Plain MSVC, static runtime, no other dependency. Adjust VSPATH if Visual
REM Studio is installed elsewhere.

setlocal
set "VSPATH=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"

if not exist "%VSPATH%" (
    echo Could not find vcvars64.bat at:
    echo   %VSPATH%
    echo Edit VSPATH in this script to point at your Visual Studio install.
    exit /b 1
)

call "%VSPATH%" >nul 2>&1

cl /nologo /EHsc /W4 /WX /O2 /MT /D_CRT_SECURE_NO_WARNINGS /I "%~dp0.." ^
   "%~dp0nmeagen.cpp" "%~dp0..\nmea_sim.cpp" /Fo"%~dp0\" /Fe:"%~dp0nmeagen.exe" /link winmm.lib
if errorlevel 1 exit /b 1
echo Built %~dp0nmeagen.exe
