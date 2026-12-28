# The three libraries of IEEE Std 1516.1-2025, 12.12.1.1.
#
# They need each other: the RTI library asks LogicalTimeFactoryFactory (logical time library) and
# AuthorizerFactoryFactory (authorization library) for factories, and those two forward the standard names to
# the RTI library. A federation may replace either by its own. The RTI library is therefore linked against
# stand-ins of the two, which have their names and symbols and are never installed; the real ones are linked
# against the RTI library, and take the place of the stand-ins when a program runs.
set(MICRORTI_RTI_NAME "rti1516_2025" CACHE STRING "File name of the RTI library")
set(MICRORTI_FEDTIME_NAME "fedtime1516_2025" CACHE STRING "File name of the logical time library")
set(MICRORTI_AUTHORIZER_NAME "authorizer1516_2025" CACHE STRING "File name of the authorization library")

set(_parts microrti_foundation microrti_time microrti_encoding microrti_core)
set(_objects)
foreach (part IN LISTS _parts)
   list(APPEND _objects $<TARGET_OBJECTS:${part}>)
endforeach ()

add_library(microrti_rti ${_objects})
add_library(microrti_fedtime fedtime/LogicalTimeFactoryFactory.cpp)
add_library(microrti_authorizer libauth/AuthorizerFactoryFactory.cpp)
add_library(MicroRTI::rti ALIAS microrti_rti)
add_library(MicroRTI::fedtime ALIAS microrti_fedtime)
add_library(MicroRTI::authorizer ALIAS microrti_authorizer)

set_target_properties(microrti_rti PROPERTIES OUTPUT_NAME "${MICRORTI_RTI_NAME}" LINKER_LANGUAGE CXX)
set_target_properties(microrti_fedtime PROPERTIES OUTPUT_NAME "${MICRORTI_FEDTIME_NAME}")
set_target_properties(microrti_authorizer PROPERTIES OUTPUT_NAME "${MICRORTI_AUTHORIZER_NAME}")

microrti_compile_settings(microrti_rti)
microrti_part_of(microrti_rti RTI)
foreach (library fedtime authorizer)
   string(TOUPPER ${library} _macro)
   microrti_compile_settings(microrti_${library})
   microrti_part_of(microrti_${library} ${_macro})
endforeach ()

target_link_libraries(microrti_rti PRIVATE microrti_core_c Threads::Threads)
if (TARGET microrti_core_build)
   add_dependencies(microrti_rti microrti_core_build)
endif ()

if (BUILD_SHARED_LIBS)
   foreach (library fedtime authorizer)
      string(TOUPPER ${library} _macro)
      add_library(microrti_${library}_standin SHARED standins/${library}.cpp)
      microrti_compile_settings(microrti_${library}_standin)
      microrti_part_of(microrti_${library}_standin ${_macro})
      # The classes of the RTI library the stand-in names are only declared there.
      target_compile_definitions(microrti_${library}_standin PRIVATE BUILDING_RTI)
      get_target_property(_name microrti_${library} OUTPUT_NAME)
      set_target_properties(microrti_${library}_standin PROPERTIES
         OUTPUT_NAME "${_name}"
         ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/standins"
         LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/standins"
         RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/standins")
      # By its linker file, not as a target: the folder of the stand-in must not become a run path.
      target_link_libraries(microrti_rti PRIVATE "$<TARGET_LINKER_FILE:microrti_${library}_standin>")
      add_dependencies(microrti_rti microrti_${library}_standin)
      target_link_libraries(microrti_${library} PUBLIC microrti_rti)
   endforeach ()
else ()
   target_link_libraries(microrti_fedtime PUBLIC microrti_rti)
   target_link_libraries(microrti_authorizer PUBLIC microrti_rti)
   target_link_libraries(microrti_rti PUBLIC microrti_fedtime microrti_authorizer)
endif ()
