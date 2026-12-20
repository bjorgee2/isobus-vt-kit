# isobus-vt-kit
#
# ESP-IDF: add it as a component, either with the component manager
# (main/idf_component.yml, see README) or via EXTRA_COMPONENT_DIRS. The
# component "isobus-vt-kit" also builds AgIsoStack++ and exports its headers,
# so a project needs nothing else for ISOBUS. Projects that already build
# AgIsoStack++ themselves (a component named "agisostack") can set the
# environment variable VTKIT_EXTERNAL_AGISOSTACK=1 to use theirs.
#
# Host (PC): cmake -S . -B build && cmake --build build && ctest --test-dir build
#   AgIsoStack++ comes from AGISOSTACK_DIR, third_party/, or is downloaded
#   (cmake/agisostack.cmake).
cmake_minimum_required(VERSION 3.16)

if(ESP_PLATFORM)
  set(VTKIT_IDF_REQUIRES driver esp_timer pthread freertos)
  if(DEFINED ENV{VTKIT_EXTERNAL_AGISOSTACK} AND "$ENV{VTKIT_EXTERNAL_AGISOSTACK}")
    list(APPEND VTKIT_IDF_REQUIRES agisostack)
    set(VTKIT_OWN_AGISOSTACK OFF)
  else()
    set(VTKIT_OWN_AGISOSTACK ON)
  endif()

  # First pass (dependency scan, script mode): only the requirements matter.
  if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(REQUIRES ${VTKIT_IDF_REQUIRES})
    return()
  endif()

  file(GLOB VTKIT_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
  file(GLOB VTKIT_SESSION_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/session/*.cpp")
  file(GLOB VTKIT_ESP_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/esp/*.cpp")
  set(VTKIT_SRCS ${VTKIT_CORE_SOURCES} ${VTKIT_SESSION_SOURCES} ${VTKIT_ESP_SOURCES})
  set(VTKIT_INCLUDES "include")
  if(VTKIT_OWN_AGISOSTACK)
    include(${CMAKE_CURRENT_LIST_DIR}/cmake/agisostack.cmake)
    vtkit_find_agisostack()
    set(AGIS "${VTKIT_AGISOSTACK_DIR}")
    file(GLOB AGIS_SOURCES "${AGIS}/isobus/src/*.cpp" "${AGIS}/utility/src/*.cpp")
    list(APPEND AGIS_SOURCES "${AGIS}/hardware_integration/src/can_hardware_interface.cpp"
                             "${AGIS}/hardware_integration/src/twai_plugin.cpp")
    list(APPEND VTKIT_SRCS ${AGIS_SOURCES})
    list(APPEND VTKIT_INCLUDES "${AGIS}/isobus/include" "${AGIS}/utility/include" "${AGIS}/hardware_integration/include")
  endif()

  idf_component_register(
    SRCS ${VTKIT_SRCS}
    INCLUDE_DIRS ${VTKIT_INCLUDES}
    PRIV_INCLUDE_DIRS "src"
    REQUIRES ${VTKIT_IDF_REQUIRES})

  if(VTKIT_OWN_AGISOSTACK)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC CAN_PORT_MAXIMUM_VALUE=1 ISOBUS_TWAI_AVAILABLE)
    # Third-party code: don't let its warnings fail the build.
    set_source_files_properties(${AGIS_SOURCES} PROPERTIES COMPILE_OPTIONS
                                "-Wno-error;-Wno-missing-field-initializers;-Wno-unused-parameter")
    message(STATUS "isobus-vt-kit: AgIsoStack++ from ${AGIS}")
  endif()
  return()
endif()

project(isobus_vt_kit VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(vtkit_core STATIC src/pool_writer.cpp src/terminals.cpp src/rejection.cpp)
add_library(vtkit::core ALIAS vtkit_core)
target_include_directories(vtkit_core PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)
target_compile_features(vtkit_core PUBLIC cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(vtkit_core PRIVATE -Wall -Wextra -Wpedantic -Werror -Wconversion -Wno-sign-conversion)
endif()

# Simulated VT for host tests (frame level, no dependencies)
add_library(vtkit_sim STATIC src/host/sim_vt.cpp)
add_library(vtkit::sim ALIAS vtkit_sim)
target_include_directories(vtkit_sim PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include)
target_compile_features(vtkit_sim PUBLIC cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(vtkit_sim PRIVATE -Wall -Wextra -Wpedantic -Werror -Wconversion -Wno-sign-conversion)
endif()

# AgIsoStack++ (only for the host tools: validation and preview). Skipped
# when the parent project already provides isobus::Isobus.
option(VTKIT_HOST_TOOLS "Build vtkit::host (needs AgIsoStack++, downloaded if not found)" ON)
if(VTKIT_HOST_TOOLS AND NOT TARGET isobus::Isobus)
  include(${CMAKE_CURRENT_LIST_DIR}/cmake/agisostack.cmake)
  vtkit_find_agisostack()
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  if(CAN_STACK_DISABLE_THREADS)
    # The VirtualCAN driver needs threads; the threadless tests bring their own
    set(CAN_DRIVER "SocketCAN" CACHE STRING "" FORCE)
  else()
    set(CAN_DRIVER "VirtualCAN" CACHE STRING "" FORCE)
  endif()
  add_subdirectory(${VTKIT_AGISOSTACK_DIR} agisostack EXCLUDE_FROM_ALL)
endif()

if(TARGET isobus::Isobus)
  # The VT session (portable: same code as on ESP-IDF and Arduino). Runs the
  # VT client from poll() if AgIsoStack++ is built with CAN_STACK_DISABLE_THREADS.
  add_library(vtkit_session STATIC src/session/vt_session.cpp src/session/log_sink.cpp src/session/isobus_fixes.cpp
                                   src/session/platform.cpp)
  add_library(vtkit::session ALIAS vtkit_session)
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24 AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_link_libraries(vtkit_session PUBLIC vtkit_core "$<LINK_GROUP:RESCAN,isobus::Isobus,isobus::HardwareIntegration>" isobus::Utility)
  else()
    target_link_libraries(vtkit_session PUBLIC vtkit_core isobus::Isobus isobus::HardwareIntegration isobus::Utility)
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(vtkit_session PRIVATE -Wall -Wextra)
  endif()

  # Validation and previews use AgIsoStack++'s VT server, which needs threads
  if(NOT CAN_STACK_DISABLE_THREADS)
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
endif()

option(VTKIT_BUILD_TESTS "Build isobus-vt-kit tests" ${PROJECT_IS_TOP_LEVEL})
if(VTKIT_BUILD_TESTS)
  enable_testing()
  add_executable(vtkit_core_tests test/core_tests.cpp)
  target_link_libraries(vtkit_core_tests PRIVATE vtkit_core)
  add_test(NAME vtkit_core_tests COMMAND vtkit_core_tests)
  if(TARGET vtkit_session AND CAN_STACK_DISABLE_THREADS)
    # VtSession without threads (as on Arduino) against the simulated VT:
    #   cmake -S . -B build-nothreads -DCAN_STACK_DISABLE_THREADS=ON
    add_executable(vtkit_session_tests test/session_tests.cpp)
    target_link_libraries(vtkit_session_tests PRIVATE vtkit_session vtkit_sim)
    add_test(NAME vtkit_session_tests COMMAND vtkit_session_tests)
  endif()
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
