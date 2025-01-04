cmake_minimum_required(VERSION 3.10)
project(chip8)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-Wall -Wextra -pedantic -Werror)

set(CHIP8_SRCS
  src/chip8.c
  src/chip8-sdl.c)

set(CHIP8_DIS_SRCS
  src/chip8-dis.c)

add_executable(chip8 ${CHIP8_SRCS})
find_package(SDL2 REQUIRED)
target_include_directories(chip8 PRIVATE ${SDL2_INCLUDE_DIRS})
target_link_libraries(chip8 ${SDL2_LIBRARIES})

add_executable(chip8-dis ${CHIP8_DIS_SRCS})
