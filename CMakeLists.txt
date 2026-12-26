cmake_minimum_required(VERSION 3.24)
project(GlassDesk LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "GlassDesk currently targets Windows only.")
endif()

add_executable(GlassDesk WIN32
  src/main.cpp
)

target_compile_features(GlassDesk PRIVATE cxx_std_17)
target_compile_definitions(GlassDesk PRIVATE
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
)
target_link_libraries(GlassDesk PRIVATE
  dwmapi
  shell32
  shcore
)

if(MSVC)
  target_compile_options(GlassDesk PRIVATE /W4 /permissive- /EHsc)
  set_property(TARGET GlassDesk PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
  )
endif()

set_target_properties(GlassDesk PROPERTIES
  OUTPUT_NAME "GlassDesk"
  WIN32_EXECUTABLE TRUE
)
