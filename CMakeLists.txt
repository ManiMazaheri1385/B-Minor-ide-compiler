cmake_minimum_required(VERSION 4.3)
project(B_Minor_ide_compiler)

set(CMAKE_CXX_STANDARD 20)

include_directories(src)

add_executable(bminor
        src/token.cpp
        src/lexer.cpp
        src/ast.cpp
        src/parser.cpp
        src/highlighter.cpp
)
