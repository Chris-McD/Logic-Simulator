cmake_minimum_required(VERSION 4.1)

project(LogiSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Catch2 3 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

qt_standard_project_setup()

qt_add_executable(main
    src/app/main.cpp
    src/app/qtwrappers.cpp
    src/app/mainwindow/mainwindow.cpp
    src/app/circuitview/circuitview.cpp
    src/app/circuitscene/circuitscene.cpp
)
target_link_libraries(main PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)

<<<<<<< Updated upstream
target_compile_options(main PRIVATE -fsanitize=address -Wall -Wextra -O2 -g -D_GLIBCXX_ASSERTIONS)
target_link_options(main PRIVATE -fsanitize=address -Wall -Wextra -O2 -g -D_GLIBCXX_ASSERTIONS)
=======
qt_add_executable(main ${SOURCES} src/save.cpp)

target_link_libraries(main PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)

>>>>>>> Stashed changes

add_executable(tests src/tests.cpp)

target_link_libraries(tests PRIVATE Catch2::Catch2WithMain)

# google ASAN
target_compile_options(tests PRIVATE -fsanitize=address -Wall -Wextra -O2 -g )
target_link_options(tests PRIVATE -fsanitize=address -Wall -Wextra -O2 -g)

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
