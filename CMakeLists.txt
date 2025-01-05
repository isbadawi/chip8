cmake_minimum_required(VERSION 3.10)
project(chip8 C)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL2 REQUIRED)

add_compile_options(-Wall -Wextra -pedantic -Werror)

add_executable(chip8
  src/chip8.c
  src/chip8-sdl.c)
target_link_libraries(chip8 PRIVATE SDL2::SDL2)

add_executable(chip8-dis
  src/chip8.c
  src/chip8-dis.c)
