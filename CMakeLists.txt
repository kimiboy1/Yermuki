cmake_minimum_required(VERSION 3.16)
project(Yermuki C)
set(CMAKE_C_STANDARD 11)

find_package(SDL2 REQUIRED)

add_executable(Yermuki
  src/main.c
  src/core_loader.c
)

target_include_directories(Yermuki PRIVATE include src ${SDL2_INCLUDE_DIRS})
target_link_libraries(Yermuki PRIVATE ${SDL2_LIBRARIES})
if(WIN32)
  target_link_libraries(Yermuki PRIVATE ws2_32)
endif()
