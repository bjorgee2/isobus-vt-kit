# isobus-vt-kit
#
# ESP-IDF: add this directory to EXTRA_COMPONENT_DIRS. It becomes the
# component "isobus-vt-kit" and needs a component named "agisostack" that
# builds AgIsoStack++ (see README).
#
# Host (PC): cmake -S . -B build && cmake --build build && ctest --test-dir build
#   AGISOSTACK_DIR: AgIsoStack++ checkout (default third_party/AgIsoStack-plus-plus,
#   fetched by tools/fetch_agisostack.sh). Without it, only the core library
#   and the tests that don't need it are built.
cmake_minimum_required(VERSION 3.16)

if(ESP_PLATFORM)
  file(GLOB VTKIT_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
  file(GLOB VTKIT_ESP_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/esp/*.cpp")
  idf_component_register(
    SRCS ${VTKIT_CORE_SOURCES} ${VTKIT_ESP_SOURCES}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src"
    REQUIRES agisostack driver esp_timer)
  return()
endif()

project(isobus_vt_kit VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(vtkit_core STATIC src/pool_writer.cpp src/terminals.cpp src/rejection.cpp)
add_library(vtkit::core ALIAS vtkit_core)
target_include_directories(vtkit_core PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)
target_compile_features(vtkit_core PUBLIC cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(vtkit_core PRIVATE -Wall -Wextra -Wpedantic -Werror -Wconversion -Wno-sign-conversion)
endif()

# AgIsoStack++ (only for the host tools: validation and preview)
set(AGISOSTACK_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/AgIsoStack-plus-plus CACHE PATH "AgIsoStack-plus-plus checkout")
if(NOT TARGET isobus::Isobus AND EXISTS ${AGISOSTACK_DIR}/CMakeLists.txt)
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(CAN_DRIVER "VirtualCAN" CACHE STRING "" FORCE)
  add_subdirectory(${AGISOSTACK_DIR} agisostack EXCLUDE_FROM_ALL)
endif()

if(TARGET isobus::Isobus)
  add_library(vtkit_host STATIC src/host/validate.cpp src/host/render_svg.cpp)
  add_library(vtkit::host ALIAS vtkit_host)
  # Isobus and HardwareIntegration are static libraries that need each other
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_link_libraries(vtkit_host PUBLIC vtkit_core "$<LINK_GROUP:RESCAN,isobus::Isobus,isobus::HardwareIntegration>" isobus::Utility)
  else()
    target_link_libraries(vtkit_host PUBLIC vtkit_core isobus::Isobus isobus::HardwareIntegration isobus::Utility)
  endif()

  add_executable(vtkit_iop_preview tools/iop_preview.cpp)
  target_link_libraries(vtkit_iop_preview PRIVATE vtkit_host)
endif()

option(VTKIT_BUILD_TESTS "Build isobus-vt-kit tests" ${PROJECT_IS_TOP_LEVEL})
if(VTKIT_BUILD_TESTS)
  enable_testing()
  add_executable(vtkit_core_tests test/core_tests.cpp)
  target_link_libraries(vtkit_core_tests PRIVATE vtkit_core)
  add_test(NAME vtkit_core_tests COMMAND vtkit_core_tests)
  if(TARGET vtkit_host)
    add_executable(vtkit_pool_tests test/pool_tests.cpp)
    target_link_libraries(vtkit_pool_tests PRIVATE vtkit_host)
    add_test(NAME vtkit_pool_tests COMMAND vtkit_pool_tests)
    # VT swap / offline behaviour of the network manager (docs/LESSONS.md)
    add_executable(vtkit_vt_swap_test test/vt_swap_test.cpp)
    target_link_libraries(vtkit_vt_swap_test PRIVATE vtkit_host)
    add_test(NAME vt_swap_same_address COMMAND vtkit_vt_swap_test 0x26)
    add_test(NAME vt_swap_other_address COMMAND vtkit_vt_swap_test 0x27)
    add_test(NAME vt_swap_without_rollcall_is_stuck COMMAND vtkit_vt_swap_test 0x27 norollcall)
    add_test(NAME vt_rebind_between_live_vts COMMAND vtkit_vt_swap_test rebind)
    set_tests_properties(vt_rebind_between_live_vts vt_swap_same_address vt_swap_other_address vt_swap_without_rollcall_is_stuck PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
  endif()
endif()
