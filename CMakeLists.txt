cmake_minimum_required(VERSION 3.24)
project(VisualVerse LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "VisualVerse currently targets Windows only.")
endif()

add_executable(VisualVerse WIN32 src/main.cpp)
target_compile_features(VisualVerse PRIVATE cxx_std_17)
target_compile_definitions(VisualVerse PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(VisualVerse PRIVATE user32 gdi32 dwmapi shell32 shcore)

if(MSVC)
  target_compile_options(VisualVerse PRIVATE /W4 /permissive- /EHsc)
  set_property(TARGET VisualVerse PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set_target_properties(VisualVerse PROPERTIES
  OUTPUT_NAME "VisualVerse"
  WIN32_EXECUTABLE TRUE)
