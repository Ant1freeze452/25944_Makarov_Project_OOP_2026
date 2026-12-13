cmake_minimum_required(VERSION 3.15)
project(CafeOrderTracker LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_TESTING "Build the Cafe Order Tracker GoogleTest suite" OFF)

function(configure_cafe_target target)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_subdirectory(src/core)
add_subdirectory(src/console)

add_executable(cafe_orders src/app/main.cpp)
target_link_libraries(cafe_orders PRIVATE cafe_console)
configure_cafe_target(cafe_orders)

if(MINGW)
    target_link_options(cafe_orders PRIVATE -municode)
endif()

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
