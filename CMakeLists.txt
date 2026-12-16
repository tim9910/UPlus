cmake_minimum_required(VERSION 3.20)
project(UPlus VERSION 1.0.0 LANGUAGES CXX C)

# C++17 標準設定
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 編譯警告選項
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# 搜尋 LLVM 套件
find_package(LLVM REQUIRED CONFIG)
message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "Using LLVMConfig.cmake in: ${LLVM_DIR}")

# LLVM headers and definitions
include_directories(${LLVM_INCLUDE_DIRS})
separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND ${LLVM_DEFINITIONS})
add_definitions(${LLVM_DEFINITIONS_LIST})

# LLVM libraries (Core, Support, Analysis, MC etc.)
llvm_map_components_to_libnames(LLVM_LIBS
    Core
    Support
    Analysis
    Target
    MC
)

# 搜尋 Bison 與 Flex 工具
find_package(BISON 3.0 REQUIRED)
find_package(FLEX 2.6 REQUIRED)

# 生成 Parser (Bison) 與 Lexer (Flex) 原始碼至 build 目錄，避免污染 src
bison_target(UPlusParser
    ${CMAKE_CURRENT_SOURCE_DIR}/src/parser.y
    ${CMAKE_CURRENT_BINARY_DIR}/parser.cpp
    DEFINES_FILE ${CMAKE_CURRENT_BINARY_DIR}/parser.hpp
)

flex_target(UPlusLexer
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lexer.l
    ${CMAKE_CURRENT_BINARY_DIR}/lexer.cpp
)

add_flex_bison_dependency(UPlusLexer UPlusParser)

# 專案原始碼清單
set(UPLUS_SOURCES
    src/uplus.cpp
    src/diagnostic.cpp
    src/ast.cpp
    src/symbol_table.cpp
    src/semantic.cpp
    src/llvm_codegen.cpp
    ${BISON_UPlusParser_OUTPUTS}
    ${FLEX_UPlusLexer_OUTPUTS}
)

# 1. 建立主編譯器執行檔 uplus
add_executable(uplus ${UPLUS_SOURCES})

target_include_directories(uplus PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_BINARY_DIR}
    ${LLVM_INCLUDE_DIRS}
)

target_link_libraries(uplus PRIVATE
    ${LLVM_LIBS}
)
