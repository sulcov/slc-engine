@echo off
rem Sestaveni SLC Engine na Windows.
rem Potrebujes bud Visual Studio (s "Desktop development with C++") nebo MinGW (g++).

where cmake >nul 2>nul
if %errorlevel%==0 (
    cmake -B build
    cmake --build build --config Release
    if exist build\Release\SLCEngine.exe (
        copy /y build\Release\SLCEngine.exe SLCEngine.exe >nul
        echo Hotovo: SLCEngine.exe
        goto :end
    )
)

where g++ >nul 2>nul
if %errorlevel%==0 (
    g++ -std=c++17 -O2 -mwindows -static src\*.cpp -o SLCEngine.exe -lopengl32 -lgdi32 -luser32
    if exist SLCEngine.exe ( echo Hotovo: SLCEngine.exe ) else ( echo Sestaveni selhalo. )
    goto :end
)

echo Nenasel jsem kompilator. Nainstaluj Visual Studio Community (C++) nebo MinGW-w64.

:end
pause
