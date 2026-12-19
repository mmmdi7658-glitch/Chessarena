cmake_minimum_required(VERSION 3.22.1)

project(chessarena LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_EXTENSIONS OFF)

add_library(chessarena SHARED

    src/chess.cpp

    src/network.cpp

    src/mcts.cpp

    src/trainer.cpp

    src/jni.cpp

)

target_include_directories(chessarena PRIVATE include)

target_compile_options(chessarena PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

find_library(log-lib log)

if(ANDROID)

    target_link_libraries(chessarena ${log-lib})

endif()
