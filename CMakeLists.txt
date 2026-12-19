cmake_minimum_required(VERSION 3.22)
project(chessarena_native_tests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(chessarena_core STATIC
    app/src/main/cpp/src/chess.cpp
    app/src/main/cpp/src/network.cpp
    app/src/main/cpp/src/mcts.cpp
    app/src/main/cpp/src/trainer.cpp
)
target_include_directories(chessarena_core PUBLIC app/src/main/cpp/include)
target_compile_options(chessarena_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
add_executable(chessarena_native_tests app/src/main/cpp/tests/perft_test.cpp)
target_link_libraries(chessarena_native_tests PRIVATE chessarena_core)
enable_testing()
add_test(NAME chessarena_native_tests COMMAND chessarena_native_tests)
# Keep test assertions active even when the suite is compiled with Release optimizations.
target_compile_options(chessarena_native_tests PRIVATE -UNDEBUG)
