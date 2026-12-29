# MicroRTI for C++: the standard C++ API of HLA 4 on the Rust client of MicroRTI.
#
# Three libraries, as IEEE Std 1516.1-2025 asks (12.12.1.1): the RTI library, the logical time library and
# the authorization library. The RTI library holds the core written in Rust (native/), behind the C interface
# of native/include/microrti_core.h.
cmake_minimum_required(VERSION 3.19)
project(microrti-cpp VERSION 0.1.1 DESCRIPTION "HLA 4 C++ federate client with an embedded RTI" LANGUAGES CXX)

if (CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
   set(MICRORTI_TOP_LEVEL ON)
else ()
   set(MICRORTI_TOP_LEVEL OFF)
endif ()

if (MICRORTI_TOP_LEVEL)
   option(BUILD_SHARED_LIBS "Build the three libraries as shared libraries" ON)
elseif (NOT DEFINED BUILD_SHARED_LIBS)
   # Shared by default inside another project too, without a word on the libraries of that project.
   set(BUILD_SHARED_LIBS ON)
endif ()
option(MICRORTI_BUILD_TESTS "Build the tests" ${MICRORTI_TOP_LEVEL})
option(MICRORTI_BUILD_EXAMPLES "Build the examples" ${MICRORTI_TOP_LEVEL})
option(MICRORTI_INSTALL "Install the libraries, their headers and the CMake package" ${MICRORTI_TOP_LEVEL})
option(MICRORTI_WERROR "Treat the warnings of the compiler as errors" OFF)
set(MICRORTI_CORE_LIBRARY "" CACHE FILEPATH "A core already built; empty: cargo builds native/")

if (MICRORTI_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
   set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif ()

if (WIN32 AND MICRORTI_TOP_LEVEL AND NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
   # A program finds its DLLs in its own directory: the tests and the examples go where the libraries go.
   set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
endif ()

include(GNUInstallDirs)
find_package(Threads REQUIRED)
list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(MicroRTICore)
include(MicroRTIHelpers)
include(MicroRTINaming)

# The parts of the library. Each is an object library, so that the tests of one part need no other.
add_subdirectory(src/foundation)
add_subdirectory(src/time)
add_subdirectory(src/encoding)
add_subdirectory(src/core)
add_subdirectory(src)
if (MICRORTI_INSTALL)
   include(MicroRTIInstall)
endif ()

if (MICRORTI_BUILD_EXAMPLES AND EXISTS "${PROJECT_SOURCE_DIR}/examples/CMakeLists.txt")
   add_subdirectory(examples)
endif ()

if (MICRORTI_BUILD_TESTS)
   enable_testing()
   add_subdirectory(tests)
endif ()
