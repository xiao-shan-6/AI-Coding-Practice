cmake_minimum_required(VERSION 3.20)

project(ai_chess LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(chess
    src/main.cpp
    src/board.cpp
    src/movegen.cpp
    src/eval.cpp
    src/search.cpp
)

target_include_directories(chess PRIVATE include)
target_link_libraries(chess PRIVATE Threads::Threads)

if(MSVC)
    target_compile_options(chess PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(chess PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
add_test(NAME chess_self_test COMMAND chess --self-test)
