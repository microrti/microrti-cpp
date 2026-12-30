# test_core_parts: the parts of the library behind the API, and the API on a link where the test plays the RTI.
microrti_add_part_test(test_core_parts PARTS foundation time core SOURCES
   callbacks_test.cpp
   codec_test.cpp
   connection_test.cpp
   handles_test.cpp
   mock.cpp
   paths_test.cpp
   samples.cpp
   schema.cpp
   services_test.cpp
   time_library.cpp
   wire_test.cpp)
target_link_libraries(test_core_parts PRIVATE microrti_core_c)
target_compile_definitions(test_core_parts PRIVATE MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# test_core_version: the library with the core of another version. The test is that core.
microrti_add_part_test(test_core_version PARTS foundation time core SOURCES
   time_library.cpp
   version_test.cpp)
target_include_directories(test_core_version SYSTEM PRIVATE "${MICRORTI_NATIVE_DIR}/include")

# test_core: the public API, linked to the three libraries like a federate, on the RTI inside the process.
microrti_add_api_test(test_core SOURCES
   circle_test.cpp
   embedded_test.cpp
   federate.cpp
   federation_test.cpp
   fom_designator_test.cpp
   octets.cpp
   octets_test.cpp
   slice_test.cpp
   system.cpp)

# test_core_network: the same API on a server in a process of its own. It has its own `main`, which exits with 77
# when there is no server: ctest then says "Skipped".
add_executable(test_core_network federate.cpp network_main.cpp network_test.cpp octets.cpp system.cpp)
microrti_compile_settings(test_core_network)
target_include_directories(test_core_network PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(test_core_network SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/tests/third_party")
target_link_libraries(test_core_network PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer Threads::Threads)
add_test(NAME test_core_network COMMAND test_core_network)
set_tests_properties(test_core_network PROPERTIES SKIP_RETURN_CODE 77)

foreach (test IN ITEMS test_core test_core_network)
   if (WIN32)
      target_link_libraries(${test} PRIVATE ws2_32)
   endif ()
   target_compile_definitions(${test} PRIVATE
      MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
      MICRORTI_TEST_FOMS="${CMAKE_CURRENT_SOURCE_DIR}/foms")
endforeach ()

# A test that waits for ever is a failure: these take seconds, a few minutes at most under a sanitizer.
set_tests_properties(test_core_parts test_core test_core_network PROPERTIES TIMEOUT 300)

# The end of a process whose federate did not resign, one scenario per process, on a server: skipped without one.
add_executable(core_exit_program exit_program.cpp system.cpp)
microrti_compile_settings(core_exit_program)
target_include_directories(core_exit_program PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(core_exit_program PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer Threads::Threads)
if (WIN32)
   target_link_libraries(core_exit_program PRIVATE ws2_32)
endif ()
target_compile_definitions(core_exit_program PRIVATE
   MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
   MICRORTI_TEST_FOMS="${CMAKE_CURRENT_SOURCE_DIR}/foms")
set(scenarios
   local leaked static namespace thread-local thread-local-thread thread-local-resign thread-local-close
   thread-local-stranger thread-local-connect
   callback-evoked callback-immediate threads)
if (UNIX)
   list(APPEND scenarios fork)
else ()
   list(APPEND scenarios namespace-plug-in)
endif ()
if (APPLE AND NOT BUILD_SHARED_LIBS)
   # A limit of static libraries there: see src/core/process_end.cpp.
   list(REMOVE_ITEM scenarios namespace)
endif ()
foreach (scenario IN LISTS scenarios)
   add_test(NAME test_core_exit_${scenario} COMMAND core_exit_program ${scenario})
   set_tests_properties(test_core_exit_${scenario} PROPERTIES
      TIMEOUT 120
      SKIP_RETURN_CODE 77
      FAIL_REGULAR_EXPRESSION "panicked")
endforeach ()

# The end of a process with an RTI ambassador in a static object of a library of the federate. The program knows
# nothing of the RTI library.
add_library(core_exit_library SHARED exit_library.cpp)
microrti_compile_settings(core_exit_library)
target_include_directories(core_exit_library PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(core_exit_library PRIVATE
   EXIT_LIBRARY
   MICRORTI_TEST_FOMS="${CMAKE_CURRENT_SOURCE_DIR}/foms")
target_link_libraries(core_exit_library PRIVATE
   MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer Threads::Threads)
add_executable(core_exit_library_program exit_library_program.cpp system.cpp)
microrti_compile_settings(core_exit_library_program)
target_include_directories(core_exit_library_program PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(core_exit_library_program PRIVATE core_exit_library Threads::Threads)
if (WIN32)
   target_link_libraries(core_exit_library_program PRIVATE ws2_32)
endif ()
target_compile_definitions(core_exit_library_program PRIVATE MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
foreach (rti embedded network)
   set(cases destroyed:immediate destroyed:evoked services:immediate services:evoked)
   if (WIN32)
      # Elsewhere `_Exit` destroys no object, and the threads that remain go on: they would use an ambassador that is
      # destroyed.
      list(APPEND cases evoking:evoked abrupt:immediate abrupt:evoked callback:immediate)
   endif ()
   if (rti STREQUAL "network" AND APPLE AND NOT BUILD_SHARED_LIBS)
      # The same limit as above.
      list(FILTER cases EXCLUDE REGEX "^services:")
   endif ()
   foreach (case IN LISTS cases)
      string(REPLACE ":" ";" case "${case}")
      list(GET case 0 scenario)
      list(GET case 1 model)
      set(name test_core_exit_library_${scenario}_${rti}_${model})
      add_test(NAME ${name} COMMAND core_exit_library_program ${scenario} ${rti} ${model})
      set_tests_properties(${name} PROPERTIES
         TIMEOUT 120
         SKIP_RETURN_CODE 77
         FAIL_REGULAR_EXPRESSION "panicked")
   endforeach ()
endforeach ()

# The DLL of a federate, unloaded with its RTI ambassador in a static object. Two of them, to unload one alone.
if (WIN32)
   foreach (library core_unload_library core_unload_library_copy)
      add_library(${library} MODULE unload_library.cpp)
      microrti_compile_settings(${library})
      target_include_directories(${library} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
      target_compile_definitions(${library} PRIVATE
         UNLOAD_LIBRARY
         MICRORTI_TEST_FOMS="${CMAKE_CURRENT_SOURCE_DIR}/foms")
      target_link_libraries(${library} PRIVATE
         MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer Threads::Threads)
   endforeach ()
   add_dependencies(core_exit_program core_unload_library)
   target_compile_definitions(core_exit_program PRIVATE MICRORTI_TEST_PLUG_IN="$<TARGET_FILE:core_unload_library>")

   # What a DLL of a federate has of the static libraries when it is built with another C runtime library: the one of
   # Debug in a Release build, and the other way round, or one of its own. That part only: the whole libraries would
   # have to be built again for each.
   foreach (library core_unload_runtime core_unload_own_runtime)
      add_library(${library} MODULE "${PROJECT_SOURCE_DIR}/src/core/process_end.cpp")
      microrti_compile_settings(${library})
      target_include_directories(${library} PRIVATE "${PROJECT_SOURCE_DIR}/src")
      target_compile_definitions(${library} PRIVATE STATIC_RTI)
      target_link_libraries(${library} PRIVATE microrti_core_c)
   endforeach ()
   set_target_properties(core_unload_runtime PROPERTIES
      MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<NOT:$<CONFIG:Debug>>:Debug>DLL")
   set_target_properties(core_unload_own_runtime PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreaded)

   add_executable(core_unload_program unload_program.cpp system.cpp)
   microrti_compile_settings(core_unload_program)
   target_include_directories(core_unload_program PRIVATE "${PROJECT_SOURCE_DIR}/tests")
   target_link_libraries(core_unload_program PRIVATE Threads::Threads ws2_32)
   target_compile_definitions(core_unload_program PRIVATE MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
   set(cases unused:own:immediate runtimes:network:immediate own-runtime:network:immediate)
   foreach (rti embedded network own)
      list(APPEND cases
         callback:${rti}:immediate receiving:${rti}:immediate
         closing:${rti}:immediate disconnecting:${rti}:immediate)
      foreach (model immediate evoked)
         list(APPEND cases connected:${rti}:${model} closed:${rti}:${model} early:${rti}:${model})
         if (NOT rti STREQUAL "own")
            list(APPEND cases two:${rti}:${model})
         endif ()
         if (NOT rti STREQUAL "network")
            list(APPEND cases again:${rti}:${model})
         endif ()
      endforeach ()
   endforeach ()
   foreach (case IN LISTS cases)
      string(REPLACE ":" ";" case "${case}")
      string(REPLACE ";" "_" name "test_core_unload_${case}")
      set(other core_unload_library_copy)
      if (case MATCHES "^runtimes")
         set(other core_unload_runtime)
      elseif (case MATCHES "^own-runtime")
         set(other core_unload_own_runtime)
      endif ()
      add_test(NAME ${name} COMMAND core_unload_program
         $<TARGET_FILE:core_unload_library> $<TARGET_FILE:${other}> ${case})
      set_tests_properties(${name} PROPERTIES
         TIMEOUT 240
         SKIP_RETURN_CODE 77
         FAIL_REGULAR_EXPRESSION "panicked")
   endforeach ()
endif ()

# The first federation of the README, and one participant alone in the chat, on the RTI inside the process.
if (TARGET hello)
   add_test(NAME example_hello COMMAND hello)
   set_tests_properties(example_hello PROPERTIES PASS_REGULAR_EXPRESSION "received: hello, federation")
   add_test(NAME example_chat COMMAND ${CMAKE_COMMAND} "-DCHAT=$<TARGET_FILE:chat>" -P
            "${CMAKE_CURRENT_SOURCE_DIR}/chat_test.cmake")
endif ()
