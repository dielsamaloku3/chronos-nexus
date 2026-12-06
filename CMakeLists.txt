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

# Route-planning comparison tool (Dijkstra, A* with landmarks, Pareto search).
add_executable(route_benchmark tools/route_benchmark.cpp src/galaxy.cpp src/optimization.cpp)
target_include_directories(route_benchmark PRIVATE include)
add_executable(exact_benchmark tools/exact_benchmark.cpp src/galaxy.cpp src/optimization.cpp)
target_include_directories(exact_benchmark PRIVATE include)

include(CTest)
if(BUILD_TESTING)
    foreach(test_name inventory fleet repair resource_event simulation reactive construction hybrid uncertainty optimization route_event metadata score world_event selective forecast_budget weighted_nearby algorithms exact)
        add_executable(${test_name}_test tests/${test_name}_test.cpp src/galaxy.cpp src/optimization.cpp)
        target_include_directories(${test_name}_test PRIVATE include)
        # Assertions are test checks and must remain active in Release builds.
        if(MSVC)
            target_compile_options(${test_name}_test PRIVATE /UNDEBUG)
        else()
            target_compile_options(${test_name}_test PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${test_name} COMMAND ${test_name}_test)
    endforeach()
    find_program(CHRONOS_PWSH NAMES pwsh)
    if(CHRONOS_PWSH)
        foreach(script Forecast Dataset KaggleImport Civilization UnseenGalaxies)
            add_test(NAME integration_${script} COMMAND ${CHRONOS_PWSH} -NoProfile -File
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/Test-${script}.ps1 -Executable $<TARGET_FILE:chronos_nexus>)
        endforeach()
    endif()
endif()
