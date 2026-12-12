@echo off
rem Builds SLC Engine on Windows.
rem Requires Visual Studio (with "Desktop development with C++") or MinGW-w64 (g++).

where cmake >nul 2>nul
if %errorlevel%==0 (
    cmake -B build
    cmake --build build --config Release
    if exist build\Release\SLCEngine.exe (
        copy /y build\Release\SLCEngine.exe SLCEngine.exe >nul
        echo Done: SLCEngine.exe
        goto :end
    )
)

where g++ >nul 2>nul
if %errorlevel%==0 (
    g++ -std=c++17 -O2 -mwindows -static src\*.cpp -o SLCEngine.exe -lopengl32 -lgdi32 -luser32 -lcomdlg32 -lshell32 -lole32 -lwinhttp -lwinmm
    if exist SLCEngine.exe ( echo Done: SLCEngine.exe ) else ( echo Build failed. )
    goto :end
)

echo No compiler found. Install Visual Studio Community (C++ workload) or MinGW-w64.

:end
pause
