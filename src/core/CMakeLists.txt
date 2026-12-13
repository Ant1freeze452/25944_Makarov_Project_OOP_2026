add_library(cafe_core
    cafe.cpp
    discount.cpp
    order.cpp
    orders_file.cpp
)
target_include_directories(cafe_core PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_compile_features(cafe_core PUBLIC cxx_std_17)
set_target_properties(cafe_core PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
)
configure_cafe_target(cafe_core)
