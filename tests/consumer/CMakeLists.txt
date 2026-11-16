# A minimal consumer of gyldan::bigint, built by tests/check_consumer.cmake
# through the installed package or through add_subdirectory.
cmake_minimum_required(VERSION 3.25)

project(gyldan-bigint-consumer LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
set(GYLDAN_BIGINT_CONSUMER_MODE "package" CACHE STRING "How to obtain gyldan-bigint: package or subdirectory")

if(GYLDAN_BIGINT_CONSUMER_MODE STREQUAL "package")
    find_package(gyldan-bigint 0.1 CONFIG REQUIRED)
    if(GYLDAN_BIGINT_EXPECTED_PREFIX)
        cmake_path(IS_PREFIX GYLDAN_BIGINT_EXPECTED_PREFIX "${gyldan-bigint_DIR}" NORMALIZE found_in_prefix)
        if(NOT found_in_prefix)
            message(FATAL_ERROR "found gyldan-bigint at ${gyldan-bigint_DIR}, not under ${GYLDAN_BIGINT_EXPECTED_PREFIX}")
        endif()
    endif()
elseif(GYLDAN_BIGINT_CONSUMER_MODE STREQUAL "subdirectory")
    add_subdirectory(${GYLDAN_BIGINT_SOURCE_DIR} gyldan-bigint)
else()
    message(FATAL_ERROR "unknown GYLDAN_BIGINT_CONSUMER_MODE: ${GYLDAN_BIGINT_CONSUMER_MODE}")
endif()

# A consumer receives the library and nothing of its tests.
foreach(test_target gtest gtest_main GTest::gtest GTest::gtest_main gyldan_bigint_tests)
    if(TARGET ${test_target})
        message(FATAL_ERROR "test target ${test_target} reached the consumer")
    endif()
endforeach()
if(EXISTS ${CMAKE_BINARY_DIR}/_deps/googletest-src)
    message(FATAL_ERROR "GoogleTest was downloaded for a consumer")
endif()

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE gyldan::bigint)

enable_testing()
add_test(NAME consumer COMMAND consumer)
