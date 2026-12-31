# A federate, as a user builds one: this project knows MicroRTI for C++ as an installed package
# (CMAKE_PREFIX_PATH) or, with FETCH=ON, as sources that FetchContent brings. Nothing here comes from the project
# above: the same directory tries a release archive.
cmake_minimum_required(VERSION 3.21)
project(package-federate LANGUAGES CXX)

option(FETCH "Build MicroRTI for C++ from its sources, with FetchContent" OFF)
if (FETCH)
   include(FetchContent)
   # FETCHCONTENT_SOURCE_DIR_MICRORTI names the sources to use in the place of these.
   FetchContent_Declare(MicroRTI
      GIT_REPOSITORY https://github.com/microrti/microrti-cpp
      GIT_TAG main)
   FetchContent_MakeAvailable(MicroRTI)
else ()
   find_package(MicroRTI 0.2 REQUIRED)
endif ()
get_target_property(_type MicroRTI::rti TYPE)

# On Windows a program finds its DLLs in its own directory. With the static libraries there is one: the core.
function(copy_runtime_dlls target directory)
   if (WIN32)
      add_custom_command(TARGET ${target} POST_BUILD
         COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
         COMMAND "${CMAKE_COMMAND}" -E copy_if_different $<TARGET_RUNTIME_DLLS:${target}> "${directory}"
         COMMAND_EXPAND_LISTS VERBATIM)
   endif ()
endfunction()

enable_testing()
function(run_federate name program own)
   add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=${program}" "-DOWN_LOGICAL_TIME=${own}"
      "-DFOM=${CMAKE_CURRENT_SOURCE_DIR}/Package.xml" -P "${CMAKE_CURRENT_SOURCE_DIR}/run_federate.cmake")
   set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endfunction()

add_executable(federate federate.cpp)
target_link_libraries(federate PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer)
copy_runtime_dlls(federate "$<TARGET_FILE_DIR:federate>")
run_federate(standard_logical_time "$<TARGET_FILE:federate>" OFF)

# A plug-in that is loaded with its symbols for all to see, alone and after another one that shows a core of another
# version: each keeps to its own core. A process of Windows has one core for all, and refuses the second version.
if (NOT WIN32)
   add_library(plug_in MODULE plug_in.cpp)
   target_link_libraries(plug_in PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer)
   add_library(other_core MODULE other_core.cpp)
   add_executable(plug_in_host plug_in_host.cpp)
   target_link_libraries(plug_in_host PRIVATE ${CMAKE_DL_LIBS})
   add_test(NAME plug_in_alone COMMAND plug_in_host "$<TARGET_FILE:plug_in>")
   add_test(NAME plug_in_after_another COMMAND plug_in_host "$<TARGET_FILE:other_core>" "$<TARGET_FILE:plug_in>")
   set_tests_properties(plug_in_alone plug_in_after_another PROPERTIES TIMEOUT 120)

   # The same from a project for CMake 3.15, whose plug-in knows MicroRTI by a static library of its own only.
   cmake_policy(PUSH)
   cmake_policy(VERSION 3.15)
   add_library(library_of_older STATIC plug_in.cpp)
   set_target_properties(library_of_older PROPERTIES POSITION_INDEPENDENT_CODE ON)
   target_link_libraries(library_of_older PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer)
   add_library(plug_in_of_older MODULE plug_in_of_library.cpp)
   target_link_libraries(plug_in_of_older PRIVATE library_of_older)
   cmake_policy(POP)
   add_test(NAME plug_in_of_older_project
      COMMAND plug_in_host "$<TARGET_FILE:other_core>" "$<TARGET_FILE:plug_in_of_older>")
   set_tests_properties(plug_in_of_older_project PROPERTIES TIMEOUT 120)
endif ()

if (NOT _type STREQUAL "SHARED_LIBRARY")
   # Static libraries: the federate holds its own LogicalTimeFactoryFactory, and the linker leaves ours out.
   add_executable(federate_own_time federate.cpp own_logical_time.cpp)
   target_link_libraries(federate_own_time PRIVATE MicroRTI::rti MicroRTI::authorizer)
   copy_runtime_dlls(federate_own_time "$<TARGET_FILE_DIR:federate_own_time>")
   run_federate(own_logical_time "$<TARGET_FILE:federate_own_time>" ON)

   # A program linked to a shared object that holds the static libraries as well. On Windows they have one core.
   if (NOT WIN32)
      add_library(core_of_library SHARED core_of_library.cpp)
      target_link_libraries(core_of_library PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer)
      add_executable(core_of_program core_of_program.cpp)
      target_link_libraries(core_of_program PRIVATE core_of_library
         MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer ${CMAKE_DL_LIBS})
      add_test(NAME own_core_each COMMAND core_of_program)
      set_tests_properties(own_core_each PROPERTIES TIMEOUT 120)
   endif ()
   return()
endif ()

# The logical time library of a federation, in the place of ours (12.12.1.1).
add_library(own_logical_time SHARED own_logical_time.cpp)
target_compile_definitions(own_logical_time PRIVATE BUILDING_FEDTIME)
target_link_libraries(own_logical_time PUBLIC MicroRTI::rti)
microrti_name_library(own_logical_time fedtime)
set_target_properties(own_logical_time PROPERTIES
   LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/own/$<CONFIG>"
   RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/own/$<CONFIG>"
   ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/own/$<CONFIG>")

# A federate linked to it.
add_executable(federate_own_time federate.cpp)
target_link_libraries(federate_own_time PRIVATE MicroRTI::rti own_logical_time MicroRTI::authorizer)
set_target_properties(federate_own_time PROPERTIES
   RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/linked/$<CONFIG>")
copy_runtime_dlls(federate_own_time "$<TARGET_FILE_DIR:federate_own_time>")
run_federate(own_logical_time "$<TARGET_FILE:federate_own_time>" ON)

# The first federate, neither compiled nor linked again, that finds it before ours.
if (WIN32)
   set(_program "${CMAKE_CURRENT_BINARY_DIR}/replaced/$<CONFIG>/$<TARGET_FILE_NAME:federate>")
   add_custom_target(replaced ALL
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/replaced/$<CONFIG>"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different $<TARGET_FILE:federate> $<TARGET_RUNTIME_DLLS:federate>
         "${CMAKE_CURRENT_BINARY_DIR}/replaced/$<CONFIG>"
      COMMAND "${CMAKE_COMMAND}" -E copy $<TARGET_FILE:own_logical_time>
         "${CMAKE_CURRENT_BINARY_DIR}/replaced/$<CONFIG>"
      DEPENDS federate own_logical_time COMMAND_EXPAND_LISTS VERBATIM)
   run_federate(replaced_logical_time "${_program}" ON)
else ()
   if (NOT APPLE)
      # Some linkers write by default a run path that goes before LD_LIBRARY_PATH.
      target_link_options(federate PRIVATE "LINKER:--enable-new-dtags")
   endif ()
   run_federate(replaced_logical_time "$<TARGET_FILE:federate>" ON)
   set_property(TEST replaced_logical_time PROPERTY ENVIRONMENT
      "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:own_logical_time>" "DYLD_LIBRARY_PATH=$<TARGET_FILE_DIR:own_logical_time>")
endif ()
