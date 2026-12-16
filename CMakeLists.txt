cmake_minimum_required(VERSION 4.1)

project(LogiSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Catch2 3 REQUIRED)
find_package(Threads REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Test WebSockets)

qt_standard_project_setup()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/*.cpp"
)

# MAIN
qt_add_executable(main ${SOURCES})

target_include_directories(main PRIVATE ${PROJECT_SOURCE_DIR}/src)

target_link_libraries(main PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::WebSockets
    Threads::Threads)

# google ASAN
if(MSVC)
    # MSVC rejects the GCC/Clang flags below; /O2 and ASAN also clash
    # with the /RTC1 checks a Debug build turns on
    target_compile_options(main PRIVATE /W4 /utf-8)
else()
# google ASAN, all warnings, extra warnings, O2 (REMOVED ADD IN PROD), 
#    debugging info (REMOVE IN PROD), catches common undefined behavior
    target_compile_options(main PRIVATE -fsanitize=address -Wall -Wextra -g -D_GLIBCXX_ASSERTIONS)
    target_link_options(main PRIVATE -fsanitize=address)
endif()

# TESTS (not qt dependent)
add_executable(tests tests/tests.cpp)

target_include_directories(tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tests PRIVATE Catch2::Catch2WithMain Threads::Threads)

if(MSVC)
    target_compile_options(tests PRIVATE /W4 /utf-8)
else()
    target_compile_options(tests PRIVATE -fsanitize=address -Wall -Wextra -O2 -g)
    target_link_options(tests PRIVATE -fsanitize=address)
endif()

# tests_gfx
file(GLOB_RECURSE UI_SRCS CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/ui/*.cpp"
)

file(GLOB_RECURSE NTWRK_SRCS CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/network/*.cpp"
)

file(GLOB_RECURSE SAVE_SRCS CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/save/*.cpp"
)

add_executable(tests_gfx
    src/ui/mainwindow/componentlibrary/componentlibrary.cpp
    src/ui/subcircuit/subcircuit-json.cpp
    src/network/
    tests/tests_gfx_geometry.cpp
    tests/tests_gfx_interaction.cpp
    tests/tests_gfx_render.cpp
    tests/tests_gfx_serialization.cpp
    tests/tests_gfx_network.cpp
    ${NTWRK_SRCS}
    ${UI_SRCS}
    ${SAVE_SRCS}
)

target_include_directories(tests_gfx PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tests_gfx PRIVATE
    Catch2::Catch2WithMain
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test Qt6::WebSockets
    Threads::Threads
)

# google ASAN
if(MSVC)
    target_compile_options(tests_gfx PRIVATE /W4 /utf-8)
else()
    target_compile_options(tests_gfx PRIVATE -fsanitize=address -Wall -Wextra -O2 -g)
    target_link_options(tests_gfx PRIVATE -fsanitize=address)
endif()

# Demo circuit, compiled in as :/demo.json 
foreach(demo_target IN ITEMS main tests_gfx)
    qt_add_resources(${demo_target} "${demo_target}_demo"
        PREFIX "/"
        BASE "${PROJECT_SOURCE_DIR}/src/ui/mainwindow"
        FILES "${PROJECT_SOURCE_DIR}/src/ui/mainwindow/demo.json"
    )
endforeach()

add_custom_target(build_all)
add_dependencies(build_all tests main tests_gfx)
