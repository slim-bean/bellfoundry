cmake_minimum_required(VERSION 3.13)
project(bellfoundry VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Threads REQUIRED)
add_library(foundry src/bell.cpp src/avx2.cpp src/instrument.cpp src/carillon.cpp)
target_link_libraries(foundry PUBLIC Threads::Threads)
target_include_directories(foundry PUBLIC include)
target_compile_features(foundry PUBLIC cxx_std_17)

add_executable(bellfoundry cli/main.cpp cli/output.cpp cli/performance.cpp)
target_link_libraries(bellfoundry PRIVATE foundry)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(foundry PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bellfoundry PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(BELLFOUNDRY_ALSA "Enable optional ALSA playback when available" ON)
if(BELLFOUNDRY_ALSA)
    find_package(ALSA QUIET)
    if(ALSA_FOUND)
        target_link_libraries(bellfoundry PRIVATE ALSA::ALSA)
    else()
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(PC_ALSA QUIET IMPORTED_TARGET alsa)
            if(PC_ALSA_FOUND)
                target_link_libraries(bellfoundry PRIVATE PkgConfig::PC_ALSA)
            endif()
        endif()
    endif()
    if(ALSA_FOUND OR PC_ALSA_FOUND)
        target_compile_definitions(bellfoundry PRIVATE HAVE_ALSA)
        message(STATUS "Native playback: ALSA")
    else()
        message(STATUS "No ALSA development files; building offline only")
    endif()
endif()

add_executable(gong-study EXCLUDE_FROM_ALL examples/gong.cpp cli/output.cpp)
target_include_directories(gong-study PRIVATE cli)
target_link_libraries(gong-study PRIVATE foundry)

include(CTest)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(BUILD_TESTING)
    add_executable(foundry_tests tests/test.cpp)
    target_link_libraries(foundry_tests PRIVATE foundry)
    add_test(NAME engine COMMAND foundry_tests)
    add_executable(carillon_tests tests/carillon.cpp)
    target_link_libraries(carillon_tests PRIVATE foundry)
    add_test(NAME carillon COMMAND carillon_tests)
    if(Python3_Interpreter_FOUND)
        add_test(NAME cli COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.py" $<TARGET_FILE:bellfoundry>)
        add_test(NAME stream COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/stream.py" $<TARGET_FILE:bellfoundry>)
    endif()
endif()

if(Python3_Interpreter_FOUND)
    add_custom_target(gongs
        COMMAND gong-study "${CMAKE_CURRENT_BINARY_DIR}/previews/gongs"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/examples/gongs.py" "${CMAKE_CURRENT_BINARY_DIR}"
        DEPENDS gong-study
        COMMENT "Rendering offline gong auditions" VERBATIM)
    add_custom_target(lab
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/lab/build.py" "${CMAKE_CURRENT_BINARY_DIR}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Building offline WebAssembly instrument" VERBATIM)
endif()
