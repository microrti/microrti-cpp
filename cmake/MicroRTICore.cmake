# The core written in Rust: a library given by MICRORTI_CORE_LIBRARY (one of a release needs no Rust), or the one
# cargo builds from native/. Two targets:
#
# * MicroRTI::core, the library itself, or on macOS the option that names a static one and hides its symbols. The
#   installed package has the same one (MicroRTIConfig.cmake.in);
# * microrti_core_c, what this project links to: its C interface, and the core with every symbol hidden.
#
# Elsewhere than on Windows the core is a static library, whole inside the RTI library, which shows none of its
# symbols. On Windows it is a DLL next to the RTI library: its C interface does not depend on the C++ run-time
# library (Release or Debug) nor on the compiler of the federate.
set(MICRORTI_NATIVE_DIR "${PROJECT_SOURCE_DIR}/native")
set(MICRORTI_CARGO_TARGET "" CACHE STRING "The Rust target of the core, when it is not the one of the machine")

if (WIN32)
   set(_microrti_core_type cdylib)
   set(_microrti_core_file microrti_core.dll)
else ()
   set(_microrti_core_type staticlib)
   set(_microrti_core_file libmicrorti_core.a)
endif ()

if (MICRORTI_CORE_LIBRARY)
   get_filename_component(MICRORTI_CORE_PATH "${MICRORTI_CORE_LIBRARY}" ABSOLUTE)
   if (NOT EXISTS "${MICRORTI_CORE_PATH}")
      message(FATAL_ERROR "MICRORTI_CORE_LIBRARY names no file: ${MICRORTI_CORE_PATH}")
   endif ()
else ()
   find_program(MICRORTI_CARGO cargo HINTS "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")
   if (NOT MICRORTI_CARGO)
      message(FATAL_ERROR "cargo was not found: install Rust (https://rustup.rs), or give MICRORTI_CORE_LIBRARY"
         " the core of a release of MicroRTI for C++")
   endif ()
   set(_microrti_cargo_arguments --release --locked --lib --crate-type ${_microrti_core_type})
   set(_microrti_core_path "${MICRORTI_NATIVE_DIR}/target/release/${_microrti_core_file}")
   set(_microrti_rust_target "${MICRORTI_CARGO_TARGET}")
   if (MICRORTI_CARGO_TARGET)
      list(APPEND _microrti_cargo_arguments --target "${MICRORTI_CARGO_TARGET}")
      set(_microrti_core_path
         "${MICRORTI_NATIVE_DIR}/target/${MICRORTI_CARGO_TARGET}/release/${_microrti_core_file}")
   elseif (NOT WIN32 AND NOT APPLE)
      execute_process(COMMAND "${MICRORTI_CARGO}" -vV WORKING_DIRECTORY "${MICRORTI_NATIVE_DIR}"
         OUTPUT_VARIABLE _microrti_rust_target ERROR_QUIET)
      string(REGEX MATCH "host: [^\n]+" _microrti_rust_target "${_microrti_rust_target}")
   endif ()
   set(_microrti_cargo "${MICRORTI_CARGO}")
   if (_microrti_rust_target MATCHES "-musl$")
      # By default a static library for musl holds a C library of its own, a second one in the process.
      set(_microrti_cargo "${CMAKE_COMMAND}" -E env
         "RUSTFLAGS=$ENV{RUSTFLAGS} -C target-feature=-crt-static" "${MICRORTI_CARGO}")
   endif ()
   file(GLOB _microrti_core_sources CONFIGURE_DEPENDS "${MICRORTI_NATIVE_DIR}/src/*.rs")
   add_custom_command(
      OUTPUT "${_microrti_core_path}"
      COMMAND ${_microrti_cargo} rustc ${_microrti_cargo_arguments}
      # cargo leaves a library that is already up to date as it is.
      COMMAND "${CMAKE_COMMAND}" -E touch "${_microrti_core_path}"
      DEPENDS ${_microrti_core_sources} "${MICRORTI_NATIVE_DIR}/Cargo.toml" "${MICRORTI_NATIVE_DIR}/Cargo.lock"
      WORKING_DIRECTORY "${MICRORTI_NATIVE_DIR}"
      COMMENT "Building the core with cargo"
      USES_TERMINAL VERBATIM)
   add_custom_target(microrti_core_build DEPENDS "${_microrti_core_path}")
   set(MICRORTI_CORE_PATH "${_microrti_core_path}")
endif ()

# What goes with the core where it is linked: what it needs of the system.
#
# Where it is a static library, its symbols are kept out of those a shared object shows, the plug-in of a user for one:
# with the functions of the core visible, a program linked to the shared object, or on Linux another plug-in loaded with
# RTLD_GLOBAL, would use that core in the place of its own, whatever its version. What does it is given as a library,
# not by target_link_options: the option of a library that a static library of the user links to in private is lost in a
# project older than CMake 3.17 (CMP0099).
if (WIN32)
   set(MICRORTI_CORE_LINK_LIBRARIES)
elseif (APPLE)
   set(MICRORTI_CORE_LINK_LIBRARIES "-framework Security" "-framework CoreFoundation" iconv)
else ()
   # For the core alone: a program whose sanitizer is hidden too allocates with it and frees with the system, or the
   # reverse, wherever another library takes part.
   get_filename_component(_microrti_core_name "${MICRORTI_CORE_PATH}" NAME)
   set(MICRORTI_CORE_LINK_LIBRARIES Threads::Threads ${CMAKE_DL_LIBS} m
      "-Wl,--exclude-libs,${_microrti_core_name}")
endif ()

if (WIN32)
   add_library(MicroRTI::core SHARED IMPORTED GLOBAL)
   set_target_properties(MicroRTI::core PROPERTIES
      IMPORTED_LOCATION "${MICRORTI_CORE_PATH}"
      IMPORTED_IMPLIB "${MICRORTI_CORE_PATH}.lib")
elseif (APPLE)
   # Here the option is what names the file, and CMake gives it to the shell as it is.
   add_library(MicroRTI::core INTERFACE IMPORTED GLOBAL)
   set_target_properties(MicroRTI::core PROPERTIES INTERFACE_LINK_LIBRARIES
      "-Xlinker -load_hidden -Xlinker \"${MICRORTI_CORE_PATH}\";${MICRORTI_CORE_LINK_LIBRARIES}")
else ()
   add_library(MicroRTI::core STATIC IMPORTED GLOBAL)
   set_target_properties(MicroRTI::core PROPERTIES
      IMPORTED_LOCATION "${MICRORTI_CORE_PATH}"
      INTERFACE_LINK_LIBRARIES "${MICRORTI_CORE_LINK_LIBRARIES}")
endif ()

add_library(microrti_core_c INTERFACE)
target_include_directories(microrti_core_c INTERFACE "$<BUILD_INTERFACE:${MICRORTI_NATIVE_DIR}/include>")
if (APPLE AND BUILD_SHARED_LIBS)
   # In the RTI library, which nobody else links the core to, a true option will do.
   target_link_options(microrti_core_c INTERFACE "LINKER:-load_hidden,${MICRORTI_CORE_PATH}")
   target_link_libraries(microrti_core_c INTERFACE ${MICRORTI_CORE_LINK_LIBRARIES})
else ()
   target_link_libraries(microrti_core_c INTERFACE MicroRTI::core)
endif ()
if (APPLE)
   # CMake sees an option there, not a file: what holds the core is to be linked again when the core is compiled
   # again. The static RTI library, that does not hold it, is made again too: that is what a federate depends on.
   set_property(TARGET microrti_core_c APPEND PROPERTY INTERFACE_LINK_DEPENDS "${MICRORTI_CORE_PATH}")
endif ()
if (TARGET microrti_core_build)
   add_dependencies(MicroRTI::core microrti_core_build)
   add_dependencies(microrti_core_c microrti_core_build)
endif ()
