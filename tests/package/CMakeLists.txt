# The libraries as a user gets them: what they export, and a federate built against the installed package and
# against the sources (tests/package/federate, a project of its own).
if (BUILD_SHARED_LIBS)
   find_package(Python3 3.8 COMPONENTS Interpreter)
   if (Python3_FOUND)
      # Clang gives the names of the declarations, whatever compiler this build uses.
      if (CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
         set(_clang "${CMAKE_CXX_COMPILER}")
      endif ()
      set(MICRORTI_CLANG "${_clang}" CACHE FILEPATH "The Clang that reads the headers for the check of the exports")
      if (NOT MICRORTI_CLANG)
         find_program(MICRORTI_CLANG_FOUND NAMES clang++)
         if (MICRORTI_CLANG_FOUND)
            set(MICRORTI_CLANG "${MICRORTI_CLANG_FOUND}")
         endif ()
      endif ()
      option(MICRORTI_REQUIRE_CLANG "Fail, instead of skipping, when there is no Clang to read the headers with" OFF)
      set(_require)
      if (MICRORTI_REQUIRE_CLANG)
         set(_require --require-clang)
      endif ()
      set(_symbols "${CMAKE_NM}")
      if (MSVC)
         get_filename_component(_tools "${CMAKE_CXX_COMPILER}" DIRECTORY)
         find_program(MICRORTI_DUMPBIN dumpbin HINTS "${_tools}" REQUIRED)
         set(_symbols "${MICRORTI_DUMPBIN}")
      endif ()
      foreach (check nothing-else every-declaration)
         add_test(NAME exports_${check} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/check_exports.py" ${check}
            --include "${PROJECT_SOURCE_DIR}/include" --rti "$<TARGET_FILE:microrti_rti>"
            --fedtime "$<TARGET_FILE:microrti_fedtime>" --authorizer "$<TARGET_FILE:microrti_authorizer>"
            --symbols "${_symbols}" --clang "${MICRORTI_CLANG}" ${_require})
         set_tests_properties(exports_${check} PROPERTIES SKIP_RETURN_CODE 77)
      endforeach ()
   elseif (MICRORTI_REQUIRE_CLANG)
      message(FATAL_ERROR "Python 3.8 was not found, and MICRORTI_REQUIRE_CLANG asks for the check of the exports")
   else ()
      message(STATUS "Python 3 was not found: the exports of the libraries are not checked")
   endif ()
endif ()

if (CMAKE_VERSION VERSION_LESS 3.21 OR NOT MICRORTI_INSTALL)
   message(STATUS "The package is not tried: it takes CMake 3.21 and MICRORTI_INSTALL")
   return()
endif ()
foreach (way installed sources)
   add_test(NAME package_${way} COMMAND "${CMAKE_COMMAND}"
      -DWAY=${way}
      "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
      "-DBINARY_DIR=${PROJECT_BINARY_DIR}"
      "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${way}"
      "-DCONFIGURATION=$<CONFIG>"
      "-DGENERATOR=${CMAKE_GENERATOR}"
      "-DPLATFORM=${CMAKE_GENERATOR_PLATFORM}"
      "-DTOOLSET=${CMAKE_GENERATOR_TOOLSET}"
      "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}"
      "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
      "-DCORE_LIBRARY=${MICRORTI_CORE_PATH}"
      "-DSHARED_LIBS=${BUILD_SHARED_LIBS}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/try_package.cmake")
   set_tests_properties(package_${way} PROPERTIES TIMEOUT 1500)
endforeach ()
