# Where AgIsoStack++ comes from, for both the ESP-IDF component and the host
# build. One pinned revision for every project that uses isobus-vt-kit.
#
#   1. AGISOSTACK_DIR (CMake variable or environment variable): your checkout
#   2. <isobus-vt-kit>/third_party/AgIsoStack-plus-plus (tools/fetch_agisostack.sh)
#   3. otherwise downloaded at configure time (FetchContent), pinned below
#
# Sets VTKIT_AGISOSTACK_DIR.

set(VTKIT_AGISOSTACK_URL "https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git")
# Tested revision. Change deliberately and run the tests (the same value is in
# tools/fetch_agisostack.sh).
set(VTKIT_AGISOSTACK_REVISION "686efa49a46b83923deae52631d3aa4bf6942297")

function(vtkit_find_agisostack)
  set(dir "")
  if(DEFINED AGISOSTACK_DIR AND NOT "${AGISOSTACK_DIR}" STREQUAL "")
    set(dir "${AGISOSTACK_DIR}")
  elseif(DEFINED ENV{AGISOSTACK_DIR} AND NOT "$ENV{AGISOSTACK_DIR}" STREQUAL "")
    set(dir "$ENV{AGISOSTACK_DIR}")
  elseif(EXISTS "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../third_party/AgIsoStack-plus-plus/isobus/src")
    get_filename_component(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../third_party/AgIsoStack-plus-plus" ABSOLUTE)
  else()
    include(FetchContent)
    # SOURCE_SUBDIR points at a folder without a CMakeLists.txt, so this only
    # downloads; the caller decides how to build it.
    FetchContent_Declare(vtkit_agisostack
      GIT_REPOSITORY "${VTKIT_AGISOSTACK_URL}"
      GIT_TAG "${VTKIT_AGISOSTACK_REVISION}"
      SOURCE_SUBDIR "vtkit-download-only")
    FetchContent_MakeAvailable(vtkit_agisostack)
    FetchContent_GetProperties(vtkit_agisostack SOURCE_DIR dir)
  endif()
  if(NOT EXISTS "${dir}/isobus/src")
    message(FATAL_ERROR "isobus-vt-kit: AgIsoStack++ not found at '${dir}'. Set AGISOSTACK_DIR to a checkout "
                        "or allow the download from ${VTKIT_AGISOSTACK_URL}.")
  endif()
  set(VTKIT_AGISOSTACK_DIR "${dir}" PARENT_SCOPE)
endfunction()
