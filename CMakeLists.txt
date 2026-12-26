cmake_minimum_required(VERSION 3.24)
project(VisualVerse VERSION 0.5.0 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "VisualVerse currently targets Windows 10/11.")
endif()

add_executable(VisualVerse WIN32
  src/main.cpp
  src/graphics/D3DGlassRenderer.cpp
)

target_include_directories(VisualVerse PRIVATE src)
target_compile_features(VisualVerse PRIVATE cxx_std_17)
target_compile_definitions(VisualVerse PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00
)
target_link_libraries(VisualVerse PRIVATE
  user32 gdi32 comctl32 dwmapi shell32 shlwapi d3d11 dxgi
)

if(MSVC)
  target_compile_options(VisualVerse PRIVATE /W4 /permissive- /EHsc /utf-8)
  set_property(TARGET VisualVerse PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set_target_properties(VisualVerse PROPERTIES
  OUTPUT_NAME "VisualVerse"
  WIN32_EXECUTABLE TRUE
)
