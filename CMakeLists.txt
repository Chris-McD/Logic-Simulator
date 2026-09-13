cmake_minimum_required(VERSION 4.1)

project(LogiSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Catch2 3 REQUIRED)
#find_package(Qt6 REQUIRED COMPONENTS Core)

#qt_standard_project_setup()

add_executable(tests src/tests.cpp)
target_link_libraries(tests PRIVATE Catch2::Catch2WithMain)

# google ASAN
target_compile_options(tests PRIVATE -fsanitize=address)
target_link_options(tests PRIVATE -fsanitize=address)

add_custom_target(build_all)
add_dependencies(build_all tests)

# run the program after build
add_custom_command(
TARGET tests POST_BUILD
COMMAND "$<TARGET_FILE:tests>"
)

