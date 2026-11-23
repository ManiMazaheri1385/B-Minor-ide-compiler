cmake_minimum_required(VERSION 3.20)
project(B_Minor_ide_compiler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CORE_SOURCES
        src/token.cpp
        src/lexer.cpp
        src/ast.cpp
        src/parser.cpp
        src/highlighter.cpp
)

add_executable(bminor
        ${CORE_SOURCES}
        src/main.cpp
)
target_include_directories(bminor PRIVATE src)

add_executable(bminor_tests
        ${CORE_SOURCES}
        tests/test_main.cpp
)
target_include_directories(bminor_tests PRIVATE src)
target_compile_definitions(bminor_tests PRIVATE SAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/samples")

enable_testing()
add_test(NAME unit_tests COMMAND bminor_tests)

target_link_options(bminor PRIVATE -static-libstdc++ -static-libgcc)

if(MINGW)
    target_link_options(bminor PRIVATE -static-libstdc++ -static-libgcc)
    target_link_options(bminor_tests PRIVATE -static-libstdc++ -static-libgcc)
endif()