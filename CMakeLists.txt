cmake_minimum_required(VERSION 3.16)
project(SLCEngine VERSION 0.20.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)

if(WIN32)
    # the program's icon
    enable_language(RC)
    list(APPEND SOURCES src/slcengine.rc)
    # WIN32 = windowed app without a console window
    add_executable(slc WIN32 ${SOURCES})
    target_link_libraries(slc PRIVATE opengl32 gdi32 user32 comdlg32 shell32 ole32 winhttp winmm ws2_32)
    if(MSVC)
        # static runtime: the .exe runs without installing the Visual C++ Redistributable
        set_property(TARGET slc PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(slc PRIVATE /W3 /utf-8)
        target_compile_definitions(slc PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_link_options(slc PRIVATE -static)
    endif()
else()
    add_executable(slc ${SOURCES})
    find_package(X11 REQUIRED)
    find_package(Threads REQUIRED)
    target_link_libraries(slc PRIVATE X11::X11 Threads::Threads ${CMAKE_DL_LIBS})
endif()

set_target_properties(slc PROPERTIES OUTPUT_NAME "SLCEngine")
