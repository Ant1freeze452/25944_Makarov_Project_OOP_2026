add_library(cafe_console STATIC console.cpp)
target_include_directories(cafe_console PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cafe_console PUBLIC cafe_core)
configure_cafe_target(cafe_console)
