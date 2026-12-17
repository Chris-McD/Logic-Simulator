cmake_minimum_required(VERSION 4.1)

project(LogiSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Single-config generators (e.g. the Makefile's `make configure`) leave
# CMAKE_BUILD_TYPE empty; default to Debug so dev builds stay instrumented.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# ASan clashes with MSVC's /RTC1 runtime checks, which Debug builds turn on.
if(MSVC)
    string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

find_package(Catch2 3 REQUIRED)
find_package(Threads REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Test WebSockets)

qt_standard_project_setup()

# Per-configuration flags applied through the $<CONFIG:...> generator
# expressions below: warnings in every configuration; ASan (plus debug
# info, libstdc++ assertions and the LOGISIM_ASAN definition on
# GCC/Clang) in Debug — on MSVC for `main` only, see the note below;
# minimal -O2 in Release (overriding CMake's default -O3), no -g, no
# ASan.
if(MSVC)
    set(LOGISIM_WARN_FLAGS /W4 /utf-8)
    # MSVC ASan caveat: ASan-instrumented code must link against ASan-built
    # static libraries, but vcpkg's prebuilt Catch2 is not — mismatched
    # annotate_* runtime guards fail the link with LNK2038. So ASan is
    # enabled for `main` only; tests/tests_gfx stay unsanitized on Windows.
    # /fsanitize=address is also compile-only on MSVC (the linker rejects
    # it with LNK4044), so no link flags are set.
    set(LOGISIM_DEBUG_COMPILE_FLAGS "")
    set(LOGISIM_MAIN_DEBUG_COMPILE_FLAGS /fsanitize=address)
    set(LOGISIM_DEBUG_LINK_FLAGS "")
    set(LOGISIM_RELEASE_COMPILE_FLAGS /O2)
else()
    set(LOGISIM_WARN_FLAGS -Wall -Wextra)
    set(LOGISIM_DEBUG_COMPILE_FLAGS -fsanitize=address -g -D_GLIBCXX_ASSERTIONS)
    set(LOGISIM_MAIN_DEBUG_COMPILE_FLAGS ${LOGISIM_DEBUG_COMPILE_FLAGS})
    set(LOGISIM_DEBUG_LINK_FLAGS -fsanitize=address)
    set(LOGISIM_RELEASE_COMPILE_FLAGS -O2)
    # Lets code referencing the LeakSanitizer interface tell that the ASan
    # runtime is linked in (it is absent from Release builds).
    set(LOGISIM_DEBUG_COMPILE_DEFINITIONS LOGISIM_ASAN=1)
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/*.cpp"
)

# MAIN
qt_add_executable(main ${SOURCES})

target_include_directories(main PRIVATE ${PROJECT_SOURCE_DIR}/src)

target_link_libraries(main PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::WebSockets
    Threads::Threads)

target_compile_options(main PRIVATE
    ${LOGISIM_WARN_FLAGS}
    $<$<CONFIG:Debug>:${LOGISIM_MAIN_DEBUG_COMPILE_FLAGS}>
    $<$<CONFIG:Release>:${LOGISIM_RELEASE_COMPILE_FLAGS}>
)
target_compile_definitions(main PRIVATE
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_COMPILE_DEFINITIONS}>
)
target_link_options(main PRIVATE
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_LINK_FLAGS}>
)

# TESTS (not qt dependent)
add_executable(tests tests/tests.cpp)

target_include_directories(tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tests PRIVATE Catch2::Catch2WithMain Threads::Threads)

target_compile_options(tests PRIVATE
    ${LOGISIM_WARN_FLAGS}
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_COMPILE_FLAGS}>
    $<$<CONFIG:Release>:${LOGISIM_RELEASE_COMPILE_FLAGS}>
)
target_compile_definitions(tests PRIVATE
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_COMPILE_DEFINITIONS}>
)
target_link_options(tests PRIVATE
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_LINK_FLAGS}>
)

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
    tests/tests_gfx_controls.cpp
    tests/tests_gfx_drilldown.cpp
    tests/tests_gfx_geometry.cpp
    tests/tests_gfx_interaction.cpp
    tests/tests_gfx_render.cpp
    tests/tests_gfx_serialization.cpp
    tests/tests_gfx_network.cpp
    tests/tests_gfx_main.cpp
    ${NTWRK_SRCS}
    ${UI_SRCS}
    ${SAVE_SRCS}
)

target_include_directories(tests_gfx PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tests_gfx PRIVATE
    Catch2::Catch2
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test Qt6::WebSockets
    Threads::Threads
)

target_compile_options(tests_gfx PRIVATE
    ${LOGISIM_WARN_FLAGS}
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_COMPILE_FLAGS}>
    $<$<CONFIG:Release>:${LOGISIM_RELEASE_COMPILE_FLAGS}>
)
target_compile_definitions(tests_gfx PRIVATE
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_COMPILE_DEFINITIONS}>
)
target_link_options(tests_gfx PRIVATE
    $<$<CONFIG:Debug>:${LOGISIM_DEBUG_LINK_FLAGS}>
)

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
