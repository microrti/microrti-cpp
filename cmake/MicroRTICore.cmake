# The core written in Rust, as the target `microrti_core_c`: a library given by MICRORTI_CORE_LIBRARY, or the
# one cargo builds from native/.
#
# Elsewhere than on Windows it is a static library, whole inside the RTI library, which shows none of its
# symbols. On Windows it is a DLL next to the RTI library: its C interface does not depend on the C++ run-time
# library (Release or Debug) nor on the compiler of the federate.
set(MICRORTI_NATIVE_DIR "${PROJECT_SOURCE_DIR}/native")

if (WIN32)
   set(_microrti_core_type cdylib)
   set(_microrti_core_file microrti_core.dll)
else ()
   set(_microrti_core_type staticlib)
   set(_microrti_core_file libmicrorti_core.a)
endif ()

if (MICRORTI_CORE_LIBRARY)
   set(_microrti_core_path "${MICRORTI_CORE_LIBRARY}")
else ()
   find_program(MICRORTI_CARGO cargo HINTS "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")
   if (NOT MICRORTI_CARGO)
      message(FATAL_ERROR "cargo was not found: install Rust (https://rustup.rs) or give MICRORTI_CORE_LIBRARY")
   endif ()
   set(_microrti_core_path "${MICRORTI_NATIVE_DIR}/target/release/${_microrti_core_file}")
   file(GLOB _microrti_core_sources CONFIGURE_DEPENDS "${MICRORTI_NATIVE_DIR}/src/*.rs")
   add_custom_command(
      OUTPUT "${_microrti_core_path}"
      COMMAND "${MICRORTI_CARGO}" rustc --release --locked --lib --crate-type ${_microrti_core_type}
      DEPENDS ${_microrti_core_sources} "${MICRORTI_NATIVE_DIR}/Cargo.toml" "${MICRORTI_NATIVE_DIR}/Cargo.lock"
      WORKING_DIRECTORY "${MICRORTI_NATIVE_DIR}"
      COMMENT "Building the core with cargo"
      USES_TERMINAL VERBATIM)
   add_custom_target(microrti_core_build DEPENDS "${_microrti_core_path}")
endif ()

add_library(microrti_core_c INTERFACE)
target_include_directories(microrti_core_c INTERFACE "$<BUILD_INTERFACE:${MICRORTI_NATIVE_DIR}/include>")
if (TARGET microrti_core_build)
   add_dependencies(microrti_core_c microrti_core_build)
endif ()
if (WIN32)
   target_link_libraries(microrti_core_c INTERFACE "${_microrti_core_path}.lib")
elseif (APPLE)
   # -load_hidden: the symbols of the core stay out of those the RTI library exports.
   target_link_options(microrti_core_c INTERFACE "LINKER:-load_hidden,${_microrti_core_path}")
   target_link_libraries(microrti_core_c INTERFACE "-framework Security" "-framework CoreFoundation" iconv)
else ()
   target_link_libraries(microrti_core_c INTERFACE "${_microrti_core_path}" Threads::Threads ${CMAKE_DL_LIBS} m)
   target_link_options(microrti_core_c INTERFACE "LINKER:--exclude-libs,ALL")
endif ()
