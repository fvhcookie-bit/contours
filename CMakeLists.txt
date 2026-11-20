cmake_minimum_required(VERSION 3.20)

project(contours LANGUAGES CXX)

# Ядро и тесты собираются по стандарту C++17.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Геометрическое ядро — статическая библиотека, без Qt и внешних зависимостей.
add_library(contour_core
    core/point.cpp
    core/contour.cpp
    core/arc_geom.cpp
    core/arc_solver.cpp
    core/line_solver.cpp
    core/block_line_solver.cpp
    core/block_arc_solver.cpp
    core/intersection.cpp
    core/contour2.cpp
    core/output.cpp
)

target_include_directories(contour_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Строгая компиляция без предупреждений (F2).
if(MSVC)
    target_compile_options(contour_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(contour_core PRIVATE -Wall -Wextra -Werror)
endif()

# Тесты подключаются отдельно, чтобы ядро не зависело от тестового фреймворка.
option(CONTOURS_BUILD_TESTS "Build tests" ON)
if(CONTOURS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
