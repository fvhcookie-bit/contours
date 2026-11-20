# Тесты геометрического ядра на GoogleTest.

include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)

# Отключаем установку и тесты самого googletest — нужны только библиотеки.
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

add_executable(core_tests
    block_test.cpp
    block_line_solver_test.cpp
    block_arc_solver_test.cpp
    intersection_test.cpp
    contour2_test.cpp
    output_test.cpp
    point_test.cpp
    contour_test.cpp
    arc_test.cpp
    arc_solver_test.cpp
    line_solver_test.cpp
)

target_link_libraries(core_tests PRIVATE
    contour_core
    GTest::gtest_main
)

if(MSVC)
    target_compile_options(core_tests PRIVATE /W4 /permissive- /EHsc)
else()
    target_compile_options(core_tests PRIVATE -Wall -Wextra -Werror)
endif()

include(GoogleTest)
gtest_discover_tests(core_tests)
