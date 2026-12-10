cmake_minimum_required(VERSION 3.20)
project(rule_vm VERSION 2.0.0 DESCRIPTION "Header-only C++23 self-modifying and serializable rule VM" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(RULE_VM_BUILD_EXAMPLES "Build and verify rule_vm examples" ON)
option(RULE_VM_INSTALL "Generate install rules" ON)

include(GNUInstallDirs)
add_library(rule_vm INTERFACE)
add_library(rule_vm::rule_vm ALIAS rule_vm)
add_library(rule_vm::kernel ALIAS rule_vm)
target_compile_features(rule_vm INTERFACE cxx_std_23)
target_include_directories(rule_vm INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/rule_vm/src>)

add_library(rule_vm_example INTERFACE)
add_library(rule_vm::rule_vm_example ALIAS rule_vm_example)
target_link_libraries(rule_vm_example INTERFACE rule_vm)
target_include_directories(rule_vm_example INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/example>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/rule_vm/example>)

file(GLOB public_headers RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/src" CONFIGURE_DEPENDS src/*.h)
if(NOT "${public_headers}" STREQUAL "rule_kit.h")
    message(FATAL_ERROR "Only rule_kit.h may reside outside src/kernel")
endif()

if(RULE_VM_BUILD_EXAMPLES)
    enable_testing()
    foreach(demo basic manual codegen self_modify copy serialize error template)
        add_executable(demo_${demo} example/demo_${demo}.cpp)
        target_link_libraries(demo_${demo} PRIVATE rule_vm::rule_vm_example)
        if(demo STREQUAL template)
            add_test(NAME demo_template COMMAND demo_template "${CMAKE_CURRENT_SOURCE_DIR}/example/programs/jit_expr.rule")
            add_test(NAME demo_template_three COMMAND demo_template "${CMAKE_CURRENT_SOURCE_DIR}/example/programs/jit_expr3.rule")
        elseif(demo STREQUAL serialize)
            add_test(NAME demo_serialize COMMAND demo_serialize "${CMAKE_CURRENT_BINARY_DIR}/demo_state.rvm")
        else()
            add_test(NAME demo_${demo} COMMAND demo_${demo})
        endif()
    endforeach()
endif()

if(RULE_VM_INSTALL)
    include(CMakePackageConfigHelpers)
    install(TARGETS rule_vm rule_vm_example EXPORT rule_vmTargets)
    install(FILES LICENSE README.md DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/rule_vm")
    install(DIRECTORY docs/ DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/rule_vm/docs" FILES_MATCHING PATTERN "*.md")
    install(DIRECTORY src/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/rule_vm/src" FILES_MATCHING PATTERN "*.h")
    install(DIRECTORY example/rule_design DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/rule_vm/example" FILES_MATCHING PATTERN "*.h")
    install(FILES example/rule_design.h example/rule_design_text.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/rule_vm/example")
    install(EXPORT rule_vmTargets NAMESPACE rule_vm:: DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/rule_vm")
    configure_package_config_file(cmake/rule_vmConfig.cmake.in "${CMAKE_CURRENT_BINARY_DIR}/rule_vmConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/rule_vm")
    write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/rule_vmConfigVersion.cmake" VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/rule_vmConfig.cmake" "${CMAKE_CURRENT_BINARY_DIR}/rule_vmConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/rule_vm")
endif()
