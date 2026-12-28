# Builds the federate of tests/package/federate with the libraries of this build tree, and runs it. Called by ctest
# (CMakeLists.txt gives the arguments). WAY is `installed`: `cmake --install`, then find_package; or `sources`:
# FetchContent, with the core of this build tree.
cmake_minimum_required(VERSION 3.21)

function(step)
   execute_process(COMMAND ${ARGN} RESULT_VARIABLE result)
   if (NOT result STREQUAL "0")
      list(JOIN ARGN " " command)
      message(FATAL_ERROR "ended with ${result}: ${command}")
   endif ()
endfunction()

file(REMOVE_RECURSE "${WORK_DIR}")
if (WAY STREQUAL "installed")
   # Moved after its installation, as an archive is.
   step("${CMAKE_COMMAND}" --install "${BINARY_DIR}" --config "${CONFIGURATION}" --prefix "${WORK_DIR}/built")
   file(RENAME "${WORK_DIR}/built" "${WORK_DIR}/prefix")
   set(options "-DCMAKE_PREFIX_PATH=${WORK_DIR}/prefix")
else ()
   set(options -DFETCH=ON "-DFETCHCONTENT_SOURCE_DIR_MICRORTI=${SOURCE_DIR}"
      "-DMICRORTI_CORE_LIBRARY=${CORE_LIBRARY}" "-DBUILD_SHARED_LIBS=${SHARED_LIBS}")
endif ()
if (PLATFORM)
   list(APPEND options -A "${PLATFORM}")
endif ()
if (TOOLSET)
   list(APPEND options -T "${TOOLSET}")
endif ()
if (NOT GENERATOR MATCHES "Visual Studio|Xcode")
   list(APPEND options "-DCMAKE_BUILD_TYPE=${CONFIGURATION}" "-DCMAKE_CXX_COMPILER=${CXX_COMPILER}")
endif ()
step("${CMAKE_COMMAND}" -S "${SOURCE_DIR}/tests/package/federate" -B "${WORK_DIR}/build" -G "${GENERATOR}"
   "-DCMAKE_CXX_FLAGS=${CXX_FLAGS}" ${options})
set(jobs "$ENV{CMAKE_BUILD_PARALLEL_LEVEL}")
if (NOT jobs)
   set(jobs 3)
endif ()
step("${CMAKE_COMMAND}" --build "${WORK_DIR}/build" --config "${CONFIGURATION}" --parallel "${jobs}")
step("${CMAKE_CTEST_COMMAND}" --test-dir "${WORK_DIR}/build" -C "${CONFIGURATION}" --output-on-failure)
