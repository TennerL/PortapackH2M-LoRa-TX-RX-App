cmake_minimum_required(VERSION 3.16)
project(portapack_lora_lab LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(lora_core
    src/lora_core.cpp
)
target_include_directories(lora_core PUBLIC include)
target_compile_options(lora_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(lora_lab_cli tools/lora_lab_cli.cpp)
target_link_libraries(lora_lab_cli PRIVATE lora_core)

enable_testing()
add_executable(lora_core_tests tests/lora_core_tests.cpp)
target_link_libraries(lora_core_tests PRIVATE lora_core)
add_test(NAME lora_core_tests COMMAND lora_core_tests)
