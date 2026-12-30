cmake_minimum_required(VERSION 3.16)
project(cpp_property VERSION 2.0.0 LANGUAGES CXX)

# check if the project is top-level
if(CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    set(CPP_PROPERTY_IS_TOPLEVEL_PROJECT ON)
else()
    set(CPP_PROPERTY_IS_TOPLEVEL_PROJECT OFF)
endif()

# options
option(CPP_PROPERTY_BUILD_TEST "Build ${PROJECT_NAME} tests" ${CPP_PROPERTY_IS_TOPLEVEL_PROJECT})
option(CPP_PROPERTY_BUILD_BENCH "Build ${PROJECT_NAME} benchmarks" OFF)

# library
include(GNUInstallDirs)
add_library(${PROJECT_NAME} INTERFACE)
add_library(${PROJECT_NAME}::${PROJECT_NAME} ALIAS ${PROJECT_NAME})
target_compile_features(${PROJECT_NAME} INTERFACE cxx_std_20)
# the macros need __VA_OPT__
target_compile_options(${PROJECT_NAME} INTERFACE $<$<CXX_COMPILER_ID:MSVC>:/Zc:preprocessor>)
# as after an installation, the warnings of the header are hidden from other projects
if(CPP_PROPERTY_IS_TOPLEVEL_PROJECT)
    set(CPP_PROPERTY_SYSTEM "")
else()
    set(CPP_PROPERTY_SYSTEM SYSTEM)
endif()
target_include_directories(${PROJECT_NAME} ${CPP_PROPERTY_SYSTEM} INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(${PROJECT_NAME} PROPERTIES VERSION ${PROJECT_VERSION})

# install
if(CPP_PROPERTY_IS_TOPLEVEL_PROJECT)
    install(
        TARGETS ${PROJECT_NAME}
        EXPORT ${PROJECT_NAME}_Targets)

    install(
        EXPORT ${PROJECT_NAME}_Targets
        FILE ${PROJECT_NAME}Targets.cmake
        NAMESPACE ${PROJECT_NAME}::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME})

    include(CMakePackageConfigHelpers)
    write_basic_package_version_file(${PROJECT_NAME}ConfigVersion.cmake
        COMPATIBILITY SameMajorVersion
        ARCH_INDEPENDENT)
    configure_package_config_file(
        "${PROJECT_SOURCE_DIR}/cmake/${PROJECT_NAME}Config.cmake.in"
        "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME})

    # install config files
    install(
        FILES "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
        "${PROJECT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME})

    # install header files
    install(
        DIRECTORY ${PROJECT_SOURCE_DIR}/include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

# test and benchmark
if(CPP_PROPERTY_BUILD_TEST OR CPP_PROPERTY_BUILD_BENCH)
    enable_testing()
    add_subdirectory(test)
endif()
