# Functions the directories of this project share.

# What every target of this project is compiled with.
function(microrti_compile_settings target)
   set_target_properties(${target} PROPERTIES
      CXX_STANDARD 14
      CXX_STANDARD_REQUIRED ON
      CXX_EXTENSIONS OFF
      CXX_VISIBILITY_PRESET hidden
      VISIBILITY_INLINES_HIDDEN ON
      POSITION_INDEPENDENT_CODE ON)
   # The headers of the standard are used as they are: their warnings are not ours.
   target_include_directories(${target} SYSTEM PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>")
   if (MSVC)
      target_compile_options(${target} PRIVATE /W4 /utf-8 /EHsc $<$<BOOL:${MICRORTI_WERROR}>:/WX>)
      # A dllexport class with a member of the C++ library (4251, 4275): inherent to the standard headers.
      target_compile_options(${target} PRIVATE /wd4251 /wd4275)
      # `if (sizeof(wchar_t) == 2)` is how a source is portable.
      target_compile_options(${target} PRIVATE /wd4127)
   else ()
      target_compile_options(${target} PRIVATE -Wall -Wextra $<$<BOOL:${MICRORTI_WERROR}>:-Werror>)
   endif ()
endfunction()

# Defines which library a target is a part of: the export macros of RTI/SpecificConfig.h.
function(microrti_part_of target library)
   if (NOT BUILD_SHARED_LIBS)
      target_compile_definitions(${target} PUBLIC STATIC_RTI STATIC_FEDTIME STATIC_AUTHORIZER)
   elseif (NOT library STREQUAL "none")
      target_compile_definitions(${target} PRIVATE BUILDING_${library})
   endif ()
endfunction()

# A part of the RTI library: an object library `microrti_<name>` from the sources of the directory.
function(microrti_add_part name)
   add_library(microrti_${name} OBJECT ${ARGN})
   microrti_compile_settings(microrti_${name})
   microrti_part_of(microrti_${name} RTI)
   target_include_directories(microrti_${name} PRIVATE "${PROJECT_SOURCE_DIR}/src")
endfunction()

# The tests of some parts, linked to the objects of those parts alone:
#    microrti_add_part_test(<name> PARTS foundation time SOURCES a_test.cpp ...)
function(microrti_add_part_test name)
   cmake_parse_arguments(ARG "" "" "PARTS;SOURCES" ${ARGN})
   add_executable(${name} ${ARG_SOURCES} $<TARGET_PROPERTY:microrti_test_main,INTERFACE_SOURCES>)
   microrti_compile_settings(${name})
   microrti_part_of(${name} RTI)
   # What such a test needs of the two other libraries, it holds.
   target_compile_definitions(${name} PRIVATE STATIC_FEDTIME STATIC_AUTHORIZER)
   if (WIN32)
      # A dllexport class is compiled whole wherever it is seen, the parts a test does not have included.
      target_compile_definitions(${name} PRIVATE STATIC_RTI)
   endif ()
   if (MSVC)
      # The parts are compiled for a DLL, and find here what they would import (4217, 4286).
      target_link_options(${name} PRIVATE /ignore:4217,4286)
   endif ()
   target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/src" "${PROJECT_SOURCE_DIR}/tests")
   target_include_directories(${name} SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/tests/third_party")
   foreach (part IN LISTS ARG_PARTS)
      target_sources(${name} PRIVATE $<TARGET_OBJECTS:microrti_${part}>)
   endforeach ()
   target_link_libraries(${name} PRIVATE Threads::Threads)
   add_test(NAME ${name} COMMAND ${name})
endfunction()

# The tests of the public API, linked to the three libraries like a federate:
#    microrti_add_api_test(<name> SOURCES a_test.cpp ...)
function(microrti_add_api_test name)
   cmake_parse_arguments(ARG "" "" "SOURCES" ${ARGN})
   add_executable(${name} ${ARG_SOURCES} $<TARGET_PROPERTY:microrti_test_main,INTERFACE_SOURCES>)
   microrti_compile_settings(${name})
   target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
   target_include_directories(${name} SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/tests/third_party")
   target_link_libraries(${name} PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer Threads::Threads)
   add_test(NAME ${name} COMMAND ${name})
endfunction()
