cmake_minimum_required(VERSION 3.16)

project(Terminal-Force LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
list(APPEND CMAKE_CXX_STANDARD_INCLUDE_DIRECTORIES
     ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})

find_package(Curses REQUIRED)

add_library(terminal_force_deps INTERFACE)

if(TARGET Curses::Curses)
  target_link_libraries(terminal_force_deps INTERFACE Curses::Curses)
else()
  target_include_directories(terminal_force_deps
                             INTERFACE ${CURSES_INCLUDE_DIR})
  target_link_libraries(terminal_force_deps INTERFACE ${CURSES_LIBRARIES})
endif()

add_executable(terminal_force src/main.c)
target_link_libraries(terminal_force PRIVATE terminal_force_deps)
