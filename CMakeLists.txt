cmake_minimum_required(VERSION 3.20)
project(IslandPerfHud LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(IslandPerfHud WIN32
    src/main.cpp
    src/config/config.cpp
    src/telemetry/etw_fps.cpp
    src/telemetry/gpu_provider.cpp
    src/telemetry/cpu_provider.cpp
    src/telemetry/telemetry_hub.cpp
    src/ui/overlay_window.cpp
    src/ui/tray_icon.cpp
    src/ui/settings_window.cpp
    src/utils/updater.cpp
    src/resources.rc
)

target_compile_definitions(IslandPerfHud PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A00000C
)

if (MINGW)
    target_link_options(IslandPerfHud PRIVATE -municode -static)
endif()

target_link_libraries(IslandPerfHud PRIVATE
    d3d11 dxgi d2d1 dwrite dcomp dwmapi uxtheme winhttp
    pdh powrprof advapi32 comctl32 comdlg32 shell32 user32 gdi32 ole32 psapi
)
