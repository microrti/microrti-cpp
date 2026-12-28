# The file names of the three libraries, which a federate finds them by when it changes its RTI without being
# relinked (12.12.1). IEEE Std 1516.1-2025, 12.12.1.1, leaves them to SISO-REF-080-2023, clause 5:
#
#    lib<rti|fedtime|authorizer>1516_<year><compiler marker>[_32][d].<so|dylib|dll>
#
# `lib` is there on Windows too, `_32` marks a 32-bit library and `d` a debug one. The compiler marker is `gcc13`,
# `clang16`, `vc143`...: a library serves the federates built with that version of the compiler or a later one.
#
# Where that document and the standard do not meet, or it is silent:
# * it was written for a standard expected in 2023 and spells the year `1516_2023`; the standard came out in 2025,
#   as its C++ namespace says, and so does the name here;
# * it lists Clang for macOS only (by the version of Xcode, which was the one of its compiler); elsewhere Clang is
#   marked in the same way.
#
# This file is installed with the package: a federation that has its own logical time or authorization library
# names it with microrti_name_library.

# The marker of the compiler of this build.
function(microrti_compiler_marker variable)
   string(REGEX MATCH "^[0-9]+" major "${CMAKE_CXX_COMPILER_VERSION}")
   if (MSVC)
      set(marker "vc${MSVC_TOOLSET_VERSION}")
   elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      set(marker "gcc${major}")
   elseif (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      set(marker "clang${major}")
   else ()
      string(TOLOWER "${CMAKE_CXX_COMPILER_ID}${major}" marker)
   endif ()
   if (CMAKE_SIZEOF_VOID_P EQUAL 4)
      string(APPEND marker "_32")
   endif ()
   set(${variable} "${marker}" PARENT_SCOPE)
endfunction()

# Gives a target the file name of the library `rti`, `fedtime` or `authorizer` of this package: a global property.
function(_microrti_file_name target library)
   get_property(name GLOBAL PROPERTY MICRORTI_NAME_${library})
   if (NOT name)
      message(FATAL_ERROR "microrti_name_library: \"${library}\" is neither rti, fedtime nor authorizer")
   endif ()
   set_target_properties(${target} PROPERTIES
      PREFIX lib
      IMPORT_PREFIX lib
      OUTPUT_NAME "${name}"
      DEBUG_POSTFIX d)
endfunction()

# Makes a shared library of a federation the one the RTI library finds in the place of `fedtime` or `authorizer`:
#    microrti_name_library(our_time fedtime)
function(microrti_name_library target library)
   _microrti_file_name(${target} ${library})
   if (UNIX AND NOT APPLE)
      # Some systems link with --as-needed: a program that calls nothing of the library itself would not name it,
      # and the RTI library would find ours, next to it.
      target_link_options(${target} INTERFACE "LINKER:--no-as-needed")
   endif ()
endfunction()
