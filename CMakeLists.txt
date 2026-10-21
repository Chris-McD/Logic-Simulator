cmake_minimum_required(VERSION 4.1)

project(LogiSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Catch2 3 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

qt_standard_project_setup()

qt_add_executable(main
    src/app/main.cpp
    src/app/qtwrappers.cpp
    src/app/mainwindow/mainwindow.cpp
    src/app/circuitview/circuitview.cpp
    src/app/circuitscene/circuitscene.cpp
    src/app/debugconsole/debugconsole.cpp
    src/protocol.cpp
    src/http.cpp
    src/server.cpp
    src/client.cpp
)
target_link_libraries(main PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)

add_executable(tests src/tests.cpp)
target_link_libraries(tests PRIVATE Catch2::Catch2WithMain)

# google ASAN
if(MSVC)
    target_compile_options(tests PRIVATE /fsanitize=address /W4)
    # ASAN is incompatible with MSVC's runtime checks and incremental linking
    string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    target_link_options(tests PRIVATE /INCREMENTAL:NO)
else()
    target_compile_options(tests PRIVATE -fsanitize=address -Wall -Wextra -O2 -g)
    target_link_options(tests PRIVATE -fsanitize=address -Wall -Wextra -O2 -g)
endif()

add_custom_target(build_all)
add_dependencies(build_all tests main)

# run the program after build
add_custom_command(
TARGET tests POST_BUILD
COMMAND "$<TARGET_FILE:tests>"
)

add_custom_command(
TARGET main POST_BUILD
COMMAND "$<TARGET_FILE:main>"
)
