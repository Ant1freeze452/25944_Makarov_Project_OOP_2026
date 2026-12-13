find_package(GTest 1.11 CONFIG QUIET)
if(NOT TARGET GTest::gtest_main)
    include(FetchContent)
    if(MSVC)
        set(gtest_force_shared_crt ON CACHE BOOL "Use the same CRT as Cafe Order Tracker" FORCE)
    endif()
    set(BUILD_GMOCK OFF CACHE BOOL "Build GoogleMock")
    set(INSTALL_GTEST OFF CACHE BOOL "Install GoogleTest")
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG b514bdc898e2951020cbdca1304b75f5950d1f59
    )
    FetchContent_MakeAvailable(googletest)
endif()

add_executable(cafe_tests
    cafe_tests.cpp
    order_tests.cpp
)
target_link_libraries(cafe_tests PRIVATE cafe_console GTest::gtest_main)
set_target_properties(cafe_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
configure_cafe_target(cafe_tests)

include(GoogleTest)
gtest_discover_tests(cafe_tests NO_PRETTY_VALUES PROPERTIES TIMEOUT 20)
