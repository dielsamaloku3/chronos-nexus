cmake_minimum_required(VERSION 3.20)
project(chronos_nexus LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(chronos_nexus
    src/main.cpp
    src/galaxy.cpp
    src/optimization.cpp
)
target_include_directories(chronos_nexus PRIVATE include)
if(MSVC)
    target_compile_options(chronos_nexus PRIVATE /W4 /permissive-)
else()
    target_compile_options(chronos_nexus PRIVATE -Wall -Wextra -Wpedantic)
endif()


include(CTest)
if(BUILD_TESTING)
    add_executable(inventory_test tests/inventory_test.cpp src/galaxy.cpp)
    target_include_directories(inventory_test PRIVATE include)
    add_test(NAME inventory_execution COMMAND inventory_test)
endif()

if(BUILD_TESTING)
    add_executable(fleet_test tests/fleet_test.cpp src/galaxy.cpp)
    target_include_directories(fleet_test PRIVATE include)
    add_test(NAME fleet_execution COMMAND fleet_test)
endif()

if(BUILD_TESTING)
    add_executable(repair_test tests/repair_test.cpp src/galaxy.cpp)
    target_include_directories(repair_test PRIVATE include)
    add_test(NAME urgent_repair COMMAND repair_test)
endif()
