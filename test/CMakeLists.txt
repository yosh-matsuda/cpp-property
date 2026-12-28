cmake_minimum_required(VERSION 3.16)

#
# COMPILER/LINKER FLAGS
#
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ENV{CMAKE_EXPORT_COMPILE_COMMANDS} ON)

if(UNIX)
    # Warnings
    set(CMAKE_CXX_FLAGS
        "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wcast-align -Wcast-qual -Wdelete-non-virtual-dtor -Wold-style-cast -Woverloaded-virtual -Wpointer-arith -Wfloat-equal -Winit-self -Wredundant-decls -Wsign-promo -Wswitch-default -Wswitch-enum -Wvariadic-macros -Wwrite-strings -Wno-unknown-pragmas"
    )

    if("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang")
        set(CMAKE_CXX_FLAGS
            "${CMAKE_CXX_FLAGS} -Wshadow"
        )
    elseif("${CMAKE_CXX_COMPILER_ID}" MATCHES "GNU")
        set(CMAKE_CXX_FLAGS
            "${CMAKE_CXX_FLAGS} -Wshadow=local -Wno-pragmas"
        )
    endif()
else() # WIN32
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W4")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# O3 optimization
if(NOT MSVC)
    string(REPLACE "-O2" "-O3" CMAKE_CXX_FLAGS_RELWITHDEBINFO ${CMAKE_CXX_FLAGS_RELWITHDEBINFO})
    string(REPLACE "-O2" "-O3" CMAKE_CXX_FLAGS_RELEASE ${CMAKE_CXX_FLAGS_RELEASE})
endif()

if(CPPPROPERTY_BUILD_TEST)
    # GTest
    find_package(GTest REQUIRED)
    include_directories(${GTEST_INCLUDE_DIRS})

    # executables
    add_executable("${PROJECT_NAME}_test" test.cpp)
    target_link_libraries("${PROJECT_NAME}_test" PRIVATE ${PROJECT_NAME} GTest::gtest GTest::gtest_main)

    add_executable("${PROJECT_NAME}_odr_test" odr_a.cpp odr_b.cpp)
    target_link_libraries("${PROJECT_NAME}_odr_test" PRIVATE ${PROJECT_NAME} GTest::gtest GTest::gtest_main)
    # The test needs two separate translation units
    set_target_properties("${PROJECT_NAME}_odr_test" PROPERTIES UNITY_BUILD OFF)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # -Wodr compares types across translation units only with -flto
        target_compile_options("${PROJECT_NAME}_odr_test" PRIVATE -flto -Werror=odr)
        target_link_options("${PROJECT_NAME}_odr_test" PRIVATE -flto -Werror=odr)
    endif()

    # add google test
    include(GoogleTest)
    gtest_discover_tests("${PROJECT_NAME}_test")
    gtest_discover_tests("${PROJECT_NAME}_odr_test")
endif()

if(CPPPROPERTY_BUILD_BENCH)
    # Google benchmark
    find_package(benchmark REQUIRED)

    # executables
    add_executable("${PROJECT_NAME}_bench" bench.cpp)
    target_link_libraries("${PROJECT_NAME}_bench" PRIVATE ${PROJECT_NAME} benchmark::benchmark)
endif()

# compile commands
if(CMAKE_EXPORT_COMPILE_COMMANDS)
    add_custom_target(gen_compile_commands ALL
        COMMENT "Generating compile_commands.json")

    # Generate a compilation database with header files
    find_program(COMPDB compdb)

    if(COMPDB)
        add_custom_command(
            TARGET gen_compile_commands
            PRE_BUILD
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            COMMAND ${COMPDB} list > ${PROJECT_SOURCE_DIR}/compile_commands.json
            COMMENT "Running compdb")

    elseif(NOT WIN32)
        message(AUTHOR_WARNING "'compdb' not found")

        # Create symbolic link instead of compdb
        add_custom_command(
            TARGET gen_compile_commands
            PRE_BUILD
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            COMMAND
            ${CMAKE_COMMAND} -E create_symlink
            ${CMAKE_BINARY_DIR}/compile_commands.json
            ${PROJECT_SOURCE_DIR}/compile_commands.json
            COMMENT "Creating symbolic link")
    endif()
endif()
