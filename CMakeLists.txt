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
        src/types.cpp
        src/symbol_table.cpp
        src/semantic.cpp
        src/intellisense.cpp
)

add_executable(bminor ${CORE_SOURCES} src/main.cpp)
target_include_directories(bminor PRIVATE src)

add_executable(bminor_tests ${CORE_SOURCES} tests/test_main.cpp)
target_include_directories(bminor_tests PRIVATE src)
target_compile_definitions(bminor_tests PRIVATE SAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/samples")

enable_testing()
add_test(NAME unit_tests COMMAND bminor_tests)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_phase2_semantic.cpp")
    add_executable(phase2_semantic_tests ${CORE_SOURCES} tests/test_phase2_semantic.cpp)
    target_include_directories(phase2_semantic_tests PRIVATE src)
    target_compile_definitions(phase2_semantic_tests PRIVATE SAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/samples")
    add_test(NAME phase2_semantic_tests COMMAND phase2_semantic_tests)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_phase2_intellisense.cpp")
    add_executable(phase2_intellisense_tests ${CORE_SOURCES} tests/test_phase2_intellisense.cpp)
    target_include_directories(phase2_intellisense_tests PRIVATE src)
    add_test(NAME phase2_intellisense_tests COMMAND phase2_intellisense_tests)
endif()

if(MINGW)
    target_link_options(bminor PRIVATE -static-libstdc++ -static-libgcc)
    target_link_options(bminor_tests PRIVATE -static-libstdc++ -static-libgcc)
    if(TARGET phase2_semantic_tests)
        target_link_options(phase2_semantic_tests PRIVATE -static-libstdc++ -static-libgcc)
    endif()
    if(TARGET phase2_intellisense_tests)
        target_link_options(phase2_intellisense_tests PRIVATE -static-libstdc++ -static-libgcc)
    endif()
endif()
