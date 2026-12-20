cmake_minimum_required(VERSION 3.25)
project(bookshelf LANGUAGES CXX)

# Without this, plain `cmake -B build` would give an unoptimised program, several times slower.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug or Release" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Address and undefined-behaviour sanitizers, for everything in a debug build.
set(sanitize $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
add_compile_options(${sanitize})
add_link_options(${sanitize})

# Third-party code is its own target, so our warning flags don't apply to it.
add_library(stb STATIC third_party/stb.cpp)
target_include_directories(stb SYSTEM PUBLIC third_party/stb)

# Everything except main(), so the program and the tests share it.
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(CURL REQUIRED)
find_package(yaml-cpp REQUIRED)
pkg_check_modules(webp REQUIRED IMPORTED_TARGET libwebp libwebpmux)
pkg_check_modules(webpdemux REQUIRED IMPORTED_TARGET libwebpdemux)  # reads animations, for the tests
add_library(bookshelf_core STATIC
    src/animate.cpp
    src/covers.cpp
    src/edit.cpp
    src/library.cpp
    src/output.cpp
    src/scene.cpp
    src/shelf.cpp
    src/text.cpp
    src/trace.cpp
    src/web.cpp)
target_include_directories(bookshelf_core PUBLIC src)
target_compile_options(bookshelf_core PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(bookshelf_core PUBLIC stb PRIVATE Threads::Threads PkgConfig::webp CURL::libcurl yaml-cpp::yaml-cpp)
target_compile_definitions(bookshelf_core PUBLIC FONT_FILE="${CMAKE_SOURCE_DIR}/fonts/CrimsonText-SemiBold.ttf")

add_executable(bookshelf src/main.cpp)
target_compile_options(bookshelf PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(bookshelf PRIVATE bookshelf_core)

enable_testing()
add_executable(tests
    tests/main.cpp
    tests/test_animate.cpp
    tests/test_camera.cpp
    tests/test_covers.cpp
    tests/test_edit.cpp
    tests/test_library.cpp
    tests/test_math.cpp
    tests/test_output.cpp
    tests/test_shelf.cpp
    tests/test_text.cpp
    tests/test_trace.cpp)
target_include_directories(tests SYSTEM PRIVATE third_party/doctest)
target_compile_options(tests PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(tests PRIVATE SAMPLES="${CMAKE_SOURCE_DIR}/tests/samples")
target_link_libraries(tests PRIVATE bookshelf_core stb PkgConfig::webpdemux)
add_test(NAME tests COMMAND tests)
