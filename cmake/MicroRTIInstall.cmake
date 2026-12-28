# `cmake --install`: the headers, the three libraries, the licences, and the package `find_package(MicroRTI)` finds.
include(CMakePackageConfigHelpers)

set(_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/MicroRTI")

install(DIRECTORY "${PROJECT_SOURCE_DIR}/include/" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
   FILES_MATCHING PATTERN "*.h")
install(TARGETS microrti_rti microrti_fedtime microrti_authorizer EXPORT MicroRTITargets
   RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
   LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
   ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
   INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
if (WIN32)
   install(FILES "${MICRORTI_CORE_PATH}" DESTINATION "${CMAKE_INSTALL_BINDIR}")
   install(FILES "${MICRORTI_CORE_PATH}.lib" DESTINATION "${CMAKE_INSTALL_LIBDIR}")
elseif (NOT BUILD_SHARED_LIBS)
   install(FILES "${MICRORTI_CORE_PATH}" DESTINATION "${CMAKE_INSTALL_LIBDIR}")
endif ()
foreach (_library rti fedtime authorizer)
   get_property(MicroRTI_NAME_${_library} GLOBAL PROPERTY MICRORTI_NAME_${_library})
endforeach ()
get_filename_component(MicroRTI_CORE_FILE "${MICRORTI_CORE_PATH}" NAME)
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/NOTICE"
   DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/microrti-cpp")

install(EXPORT MicroRTITargets NAMESPACE MicroRTI:: DESTINATION "${_package_dir}")
configure_package_config_file("${PROJECT_SOURCE_DIR}/cmake/MicroRTIConfig.cmake.in"
   "${PROJECT_BINARY_DIR}/cmake/MicroRTIConfig.cmake"
   INSTALL_DESTINATION "${_package_dir}"
   PATH_VARS CMAKE_INSTALL_INCLUDEDIR CMAKE_INSTALL_LIBDIR CMAKE_INSTALL_BINDIR)
# Before 1.0, a minor version may change what a federate sees.
write_basic_package_version_file("${PROJECT_BINARY_DIR}/cmake/MicroRTIConfigVersion.cmake"
   COMPATIBILITY SameMinorVersion)
install(FILES "${PROJECT_BINARY_DIR}/cmake/MicroRTIConfig.cmake"
   "${PROJECT_BINARY_DIR}/cmake/MicroRTIConfigVersion.cmake"
   "${PROJECT_SOURCE_DIR}/cmake/MicroRTINaming.cmake"
   DESTINATION "${_package_dir}")

# `cmake --install <build> --component core`: the core alone, which compiles the C++ sources again without Rust
# (MICRORTI_CORE_LIBRARY). The archives of the releases have it.
set(_core_files "${MICRORTI_CORE_PATH}" "${MICRORTI_NATIVE_DIR}/include/microrti_core.h")
if (WIN32)
   list(APPEND _core_files "${MICRORTI_CORE_PATH}.lib")
endif ()
install(FILES ${_core_files} DESTINATION core COMPONENT core EXCLUDE_FROM_ALL)
install(FILES "${PROJECT_SOURCE_DIR}/cmake/core-README.txt" DESTINATION core RENAME README.txt
   COMPONENT core EXCLUDE_FROM_ALL)
