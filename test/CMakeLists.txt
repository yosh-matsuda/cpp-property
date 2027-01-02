cmake_minimum_required(VERSION 3.16)

#
# COMPILER/LINKER FLAGS
#
if(NOT DEFINED CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 20)
endif()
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

if(CPP_PROPERTY_BUILD_TEST)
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

    add_executable("${PROJECT_NAME}_explicit_owner_test" explicit_owner.cpp)
    target_link_libraries("${PROJECT_NAME}_explicit_owner_test" PRIVATE ${PROJECT_NAME} GTest::gtest GTest::gtest_main)

    add_executable("${PROJECT_NAME}_long_names_test" long_names.cpp)
    target_link_libraries("${PROJECT_NAME}_long_names_test" PRIVATE ${PROJECT_NAME} GTest::gtest GTest::gtest_main)

    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/has_format.cpp"
        "#include <format>\nint main() { return static_cast<int>(std::format(\"{}\", 1).size()) - 1; }\n")
    try_compile(CPP_PROPERTY_HAS_FORMAT "${CMAKE_CURRENT_BINARY_DIR}/has_format"
        SOURCES "${CMAKE_CURRENT_BINARY_DIR}/has_format.cpp"
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON)
    if(CPP_PROPERTY_HAS_FORMAT)
        add_executable("${PROJECT_NAME}_format_test" format.cpp)
        target_link_libraries("${PROJECT_NAME}_format_test" PRIVATE ${PROJECT_NAME} GTest::gtest GTest::gtest_main)
    endif()

    # the optional header for cpp-yyjson
    find_package(cpp_yyjson 2.8 CONFIG QUIET)
    if(cpp_yyjson_FOUND)
        add_executable("${PROJECT_NAME}_yyjson_test" yyjson.cpp)
        target_link_libraries("${PROJECT_NAME}_yyjson_test"
            PRIVATE ${PROJECT_NAME} cpp_yyjson::cpp_yyjson GTest::gtest GTest::gtest_main)
        add_test(NAME Yyjson COMMAND "${PROJECT_NAME}_yyjson_test")

        # the same file with a type that must be rejected
        add_library("${PROJECT_NAME}_yyjson_fail" OBJECT EXCLUDE_FROM_ALL yyjson.cpp)
        target_link_libraries("${PROJECT_NAME}_yyjson_fail"
            PRIVATE ${PROJECT_NAME} cpp_yyjson::cpp_yyjson GTest::gtest)
        target_compile_definitions("${PROJECT_NAME}_yyjson_fail" PRIVATE CPP_PROPERTY_YYJSON_FAIL)
        add_test(NAME CompileFail.Yyjson
            COMMAND ${CMAKE_COMMAND} -E env LC_ALL=C ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target "${PROJECT_NAME}_yyjson_fail" --config $<CONFIG>)
        set_tests_properties(CompileFail.Yyjson PROPERTIES
            PASS_REGULAR_EXPRESSION "error.*the value refers to text of the JSON"
            RESOURCE_LOCK build_directory)
    endif()

    find_package(Python3 COMPONENTS Interpreter)

    # classes with many orders of properties
    if(Python3_FOUND)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS generate_orders.py)
        execute_process(
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/generate_orders.py"
                "${CMAKE_CURRENT_BINARY_DIR}/orders.cpp"
            RESULT_VARIABLE ORDERS_RESULT)
        if(NOT ORDERS_RESULT EQUAL 0)
            message(FATAL_ERROR "cannot generate the test of the orders")
        endif()
        add_executable("${PROJECT_NAME}_orders_test" "${CMAKE_CURRENT_BINARY_DIR}/orders.cpp")
        target_link_libraries("${PROJECT_NAME}_orders_test" PRIVATE ${PROJECT_NAME} GTest::gtest GTest::gtest_main)
        add_test(NAME Orders COMMAND "${PROJECT_NAME}_orders_test")
    endif()

    # the examples of the documentation
    if(Python3_FOUND AND CPP_PROPERTY_HAS_FORMAT)
        set(DOCUMENTS "${PROJECT_SOURCE_DIR}/README.md" "${PROJECT_SOURCE_DIR}/docs/design.md")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${DOCUMENTS} extract_examples.py)
        execute_process(
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/extract_examples.py"
                "${CMAKE_CURRENT_BINARY_DIR}/examples" ${DOCUMENTS}
            OUTPUT_VARIABLE EXAMPLES
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE EXAMPLES_RESULT)
        if(NOT EXAMPLES_RESULT EQUAL 0)
            message(FATAL_ERROR "cannot extract the examples of the documentation")
        endif()
        string(REPLACE "\n" ";" EXAMPLES "${EXAMPLES}")
        foreach(EXAMPLE IN LISTS EXAMPLES)
            get_filename_component(EXAMPLE_NAME "${EXAMPLE}" NAME_WE)
            file(READ "${EXAMPLE}" EXAMPLE_TEXT)
            string(FIND "${EXAMPLE_TEXT}" "cpp_property_yyjson.hpp" EXAMPLE_NEEDS_YYJSON)
            if(NOT EXAMPLE_NEEDS_YYJSON EQUAL -1 AND NOT cpp_yyjson_FOUND)
                continue()
            endif()
            add_executable("${PROJECT_NAME}_example_${EXAMPLE_NAME}" "${EXAMPLE}")
            target_link_libraries("${PROJECT_NAME}_example_${EXAMPLE_NAME}" PRIVATE ${PROJECT_NAME})
            if(NOT EXAMPLE_NEEDS_YYJSON EQUAL -1)
                target_link_libraries("${PROJECT_NAME}_example_${EXAMPLE_NAME}" PRIVATE cpp_yyjson::cpp_yyjson)
            endif()
            add_test(NAME "Example.${EXAMPLE_NAME}" COMMAND "${PROJECT_NAME}_example_${EXAMPLE_NAME}")
        endforeach()
    endif()

    # code that must be rejected, with a part of the expected message
    set(COMPILE_FAIL_MESSAGES
        "deleted"
        "operator ?\\+=|overloaded '\\+='|binary '\\+='|const object|read_only"
        "private"
        "private"
        "deleted"
        "operator ?=|overloaded '='|binary '='"
        "deleted"
        "read-only|const member function|const object"
        "a property cannot be static"
        "deleted"
        "private|protected|inaccessible"
        "private"
        "declare prop_set before the first use"
        "deleted"
        "needs a type"
        "write prop_auto"
        "write prop_auto"
        "must return a value"
        "deleted"
        "private|inaccessible"
        "write_the_type_after_prop_get|using"
        "prop_virtual_set needs prop_virtual_get"
        "must be an object type"
        "write prop_auto"
        "write prop_auto"
        "write prop_auto"
        "a setter has one parameter"
        "deleted"
        "this property belongs to another class"
        "prop_set needs a getter with the same name"
        "no base class has a property with this name")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 14)
        # needs to know the caller at compile time
        list(APPEND COMPILE_FAIL_MESSAGES "this property has no setter for this value")
    endif()
    set(COMPILE_FAIL_CASE 0)
    foreach(MESSAGE IN LISTS COMPILE_FAIL_MESSAGES)
        math(EXPR COMPILE_FAIL_CASE "${COMPILE_FAIL_CASE} + 1")
        set(COMPILE_FAIL_TARGET "${PROJECT_NAME}_compile_fail_${COMPILE_FAIL_CASE}")
        add_library(${COMPILE_FAIL_TARGET} OBJECT EXCLUDE_FROM_ALL compile_fail.cpp)
        target_link_libraries(${COMPILE_FAIL_TARGET} PRIVATE ${PROJECT_NAME})
        target_compile_definitions(${COMPILE_FAIL_TARGET} PRIVATE CPP_PROPERTY_FAIL_CASE=${COMPILE_FAIL_CASE})
        add_test(NAME "CompileFail.${COMPILE_FAIL_CASE}"
            COMMAND ${CMAKE_COMMAND} -E env LC_ALL=C ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${COMPILE_FAIL_TARGET} --config $<CONFIG>)
        # builds in the same directory cannot run at the same time
        set_tests_properties("CompileFail.${COMPILE_FAIL_CASE}" PROPERTIES
            PASS_REGULAR_EXPRESSION "error.*(${MESSAGE})"
            RESOURCE_LOCK build_directory)
    endforeach()

    # the same file without an error
    add_library("${PROJECT_NAME}_compile_pass" OBJECT compile_fail.cpp)
    target_link_libraries("${PROJECT_NAME}_compile_pass" PRIVATE ${PROJECT_NAME})

    # add google test
    include(GoogleTest)
    gtest_discover_tests("${PROJECT_NAME}_test")
    gtest_discover_tests("${PROJECT_NAME}_odr_test")
    gtest_discover_tests("${PROJECT_NAME}_explicit_owner_test")
    gtest_discover_tests("${PROJECT_NAME}_long_names_test")
    if(CPP_PROPERTY_HAS_FORMAT)
        gtest_discover_tests("${PROJECT_NAME}_format_test")
    endif()
endif()

if(CPP_PROPERTY_BUILD_BENCH)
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
