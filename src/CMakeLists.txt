# The three libraries of IEEE Std 1516.1-2025, 12.12.1.1.
#
# They need each other: the RTI library asks LogicalTimeFactoryFactory (logical time library) and
# AuthorizerFactoryFactory (authorization library) for factories, and those two forward the standard names to
# the RTI library. A federation may replace either by its own. The RTI library is therefore linked against
# stand-ins of the two, which have their names and symbols and are never installed; the real ones are linked
# against the RTI library, and take the place of the stand-ins when a program runs.
#
# The names of the files: cmake/MicroRTINaming.cmake. No version in them nor in the names the system finds the
# libraries by: the file name is the contract, and it is the same for every RTI.
microrti_compiler_marker(_marker)
set(MICRORTI_COMPILER_MARKER "" CACHE STRING
   "The compiler marker of the file names; empty: the compiler in use (${_marker})")
if (MICRORTI_COMPILER_MARKER)
   set(_marker "${MICRORTI_COMPILER_MARKER}")
endif ()
set(MICRORTI_RTI_NAME "" CACHE STRING "File name of the RTI library; empty: rti1516_2025 and the marker")
set(MICRORTI_FEDTIME_NAME "" CACHE STRING
   "File name of the logical time library; empty: fedtime1516_2025 and the marker")
set(MICRORTI_AUTHORIZER_NAME "" CACHE STRING
   "File name of the authorization library; empty: authorizer1516_2025 and the marker")
foreach (library rti fedtime authorizer)
   string(TOUPPER ${library} _macro)
   set(_name "${MICRORTI_${_macro}_NAME}")
   if (NOT _name)
      set(_name "${library}1516_2025${_marker}")
   endif ()
   set_property(GLOBAL PROPERTY MICRORTI_NAME_${library} "${_name}")
endforeach ()

set(_parts microrti_foundation microrti_time microrti_encoding microrti_core)
set(_objects)
foreach (part IN LISTS _parts)
   list(APPEND _objects $<TARGET_OBJECTS:${part}>)
endforeach ()

if (BUILD_SHARED_LIBS)
   set(_type SHARED)
else ()
   set(_type STATIC)
endif ()
add_library(microrti_rti ${_type} ${_objects})
add_library(microrti_fedtime ${_type} fedtime/LogicalTimeFactoryFactory.cpp)
add_library(microrti_authorizer ${_type} libauth/AuthorizerFactoryFactory.cpp)
set_target_properties(microrti_rti PROPERTIES LINKER_LANGUAGE CXX)
foreach (library rti fedtime authorizer)
   string(TOUPPER ${library} _macro)
   add_library(MicroRTI::${library} ALIAS microrti_${library})
   _microrti_file_name(microrti_${library} ${library})
   set_target_properties(microrti_${library} PROPERTIES EXPORT_NAME ${library})
   microrti_compile_settings(microrti_${library})
   microrti_part_of(microrti_${library} ${_macro})
   # A program finds the two other libraries next to the one it loads. The RTI library has no other run path,
   # in the build tree either: the folder of the stand-ins must never be one.
   set_target_properties(microrti_${library} PROPERTIES BUILD_WITH_INSTALL_RPATH ON)
   if (APPLE)
      set_target_properties(microrti_${library} PROPERTIES INSTALL_RPATH "@loader_path" INSTALL_NAME_DIR "@rpath")
   elseif (UNIX)
      set_target_properties(microrti_${library} PROPERTIES INSTALL_RPATH "$ORIGIN")
      # A run path LD_LIBRARY_PATH goes before (DT_RUNPATH), which is not what every linker writes by default: a
      # federation puts its own logical time library there.
      if (BUILD_SHARED_LIBS)
         target_link_options(microrti_${library} PRIVATE "LINKER:--enable-new-dtags"
            "LINKER:--version-script=${PROJECT_SOURCE_DIR}/cmake/exports.map")
         set_property(TARGET microrti_${library} APPEND PROPERTY
            LINK_DEPENDS "${PROJECT_SOURCE_DIR}/cmake/exports.map")
      endif ()
   endif ()
   target_compile_features(microrti_${library} INTERFACE cxx_std_14)
endforeach ()

if (BUILD_SHARED_LIBS OR NOT APPLE)
   target_link_libraries(microrti_rti PRIVATE $<BUILD_INTERFACE:microrti_core_c> Threads::Threads)
else ()
   # Static: what a federate links has the core, as with the installed package. On macOS microrti_core_c gives it by an
   # option, and a project older than CMake 3.17 has none of the options of what a static library links to (CMP0099).
   target_include_directories(microrti_rti PRIVATE "${MICRORTI_NATIVE_DIR}/include")
   target_link_libraries(microrti_rti PRIVATE $<BUILD_INTERFACE:MicroRTI::core> Threads::Threads)
endif ()
if (TARGET microrti_core_build)
   add_dependencies(microrti_rti microrti_core_build)
endif ()

# Windows: puts the DLL of the core in a directory. Looked at by each build, not when the RTI library is linked: a
# core compiled again leaves its import library as it was, and nothing is linked.
function(microrti_core_dll_in directory)
   add_custom_target(microrti_core_dll
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${MICRORTI_CORE_PATH}" "${directory}"
      VERBATIM)
   if (TARGET microrti_core_build)
      add_dependencies(microrti_core_dll microrti_core_build)
   endif ()
   add_dependencies(microrti_rti microrti_core_dll)
   add_dependencies(microrti_core_c microrti_core_dll)
endfunction()

if (NOT BUILD_SHARED_LIBS)
   target_link_libraries(microrti_rti PRIVATE $<INSTALL_INTERFACE:MicroRTI::core>)
   target_link_libraries(microrti_fedtime PUBLIC microrti_rti)
   target_link_libraries(microrti_authorizer PUBLIC microrti_rti)
   target_link_libraries(microrti_rti PUBLIC microrti_fedtime microrti_authorizer)
   if (WIN32 AND MICRORTI_TOP_LEVEL)
      # Next to the tests and the examples, whose own directory is the only one where they are sure to find it.
      get_property(_several GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
      microrti_core_dll_in("${CMAKE_RUNTIME_OUTPUT_DIRECTORY}$<$<BOOL:${_several}>:/$<CONFIG>>")
   endif ()
   return()
endif ()

if (WIN32)
   # The DLL of the core goes where the one of the RTI library goes: $<TARGET_RUNTIME_DLLS:...> of a federate
   # names it with the three others.
   target_link_libraries(microrti_rti INTERFACE MicroRTI::core)
   microrti_core_dll_in("$<TARGET_FILE_DIR:microrti_rti>")
elseif (APPLE)
   # A program for macOS remembers which library it found each symbol in. One that calls LogicalTimeFactoryFactory
   # or AuthorizerFactoryFactory itself, linked to an RTI library that has them too, would not start with this one
   # without the re-export; it finds the libraries of the two all the same, a federation's own included. The other
   # side of it: such a program linked to this library before the two others starts only with an RTI library that
   # has the symbols. It links to the two others first to depend on neither.
   #
   # On x86-64 the compiler exports what describes an exception class of the C++ library that the system may not
   # have (std::bad_function_call before macOS 15.4), from every library that throws it.
   target_link_options(microrti_rti PRIVATE "LINKER:-dead_strip"
      "LINKER:-unexported_symbol,__ZTINSt3__1*" "LINKER:-unexported_symbol,__ZTSNSt3__1*"
      "LINKER:-reexported_symbols_list,${PROJECT_SOURCE_DIR}/cmake/reexported.txt")
   set_property(TARGET microrti_rti APPEND PROPERTY LINK_DEPENDS "${PROJECT_SOURCE_DIR}/cmake/reexported.txt")
else ()
   # nodelete: the core has threads of its own, which must keep their code (native/include/microrti_core.h).
   target_link_options(microrti_rti PRIVATE "LINKER:--gc-sections" "LINKER:-z,nodelete")
   if (NOT CMAKE_CXX_FLAGS MATCHES "-fsanitize")
      # A function declared and not written is found here, not in the programs of the users.
      target_link_options(microrti_rti PRIVATE "LINKER:-z,defs")
   endif ()
   # The linker of a federate checks the two other libraries through this one.
   target_link_options(microrti_rti INTERFACE
      "$<BUILD_INTERFACE:LINKER:-rpath-link,$<TARGET_FILE_DIR:microrti_rti>>"
      "$<INSTALL_INTERFACE:LINKER:-rpath-link,$<INSTALL_PREFIX>/${CMAKE_INSTALL_LIBDIR}>")
endif ()

foreach (library fedtime authorizer)
   string(TOUPPER ${library} _macro)
   add_library(microrti_${library}_standin SHARED standins/${library}.cpp)
   _microrti_file_name(microrti_${library}_standin ${library})
   microrti_compile_settings(microrti_${library}_standin)
   microrti_part_of(microrti_${library}_standin ${_macro})
   # The classes of the RTI library that a stand-in names must not be exported by it, nor asked of the RTI
   # library, which is not there yet.
   target_compile_definitions(microrti_${library}_standin PRIVATE STATIC_RTI)
   set_target_properties(microrti_${library}_standin PROPERTIES
      INSTALL_NAME_DIR "@rpath"
      BUILD_WITH_INSTALL_NAME_DIR ON
      ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/standins"
      LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/standins"
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/standins")
   # By its linker file, not as a target: nothing of the package names it.
   target_link_libraries(microrti_rti PRIVATE
      "$<BUILD_INTERFACE:$<TARGET_LINKER_FILE:microrti_${library}_standin>>")
   add_dependencies(microrti_rti microrti_${library}_standin)
   target_link_libraries(microrti_${library} PUBLIC microrti_rti)
endforeach ()
