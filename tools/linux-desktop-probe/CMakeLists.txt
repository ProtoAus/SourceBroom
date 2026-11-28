cmake_minimum_required(VERSION 3.20)
project(SourceBroomLinuxDesktopProbe LANGUAGES CXX)

# An optional validation tool, never installed or linked into the editor.
find_package(Qt6 6.10 REQUIRED COMPONENTS Widgets OpenGLWidgets DBus)
add_executable(SourceBroomLinuxDesktopProbe main.cpp)
target_compile_features(SourceBroomLinuxDesktopProbe PRIVATE cxx_std_17)
target_link_libraries(SourceBroomLinuxDesktopProbe PRIVATE Qt6::Widgets Qt6::OpenGLWidgets Qt6::DBus)
