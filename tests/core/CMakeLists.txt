# test_core_parts: the parts of the library behind the API, and the API on a link where the test plays the RTI.
microrti_add_part_test(test_core_parts PARTS foundation time core SOURCES
   callbacks_test.cpp
   codec_test.cpp
   connection_test.cpp
   handles_test.cpp
   mock.cpp
   samples.cpp
   schema.cpp
   services_test.cpp
   wire_test.cpp
   "${PROJECT_SOURCE_DIR}/src/fedtime/LogicalTimeFactoryFactory.cpp")
target_link_libraries(test_core_parts PRIVATE microrti_core_c)
target_compile_definitions(test_core_parts PRIVATE MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# test_core: the public API, linked to the three libraries like a federate, on the RTI inside the process.
microrti_add_api_test(test_core SOURCES
   circle_test.cpp
   embedded_test.cpp
   federate.cpp
   federation_test.cpp
   fom_designator_test.cpp
   network_test.cpp
   slice_test.cpp
   system.cpp)
if (WIN32)
   target_link_libraries(test_core PRIVATE ws2_32)
endif ()
target_compile_definitions(test_core PRIVATE
   MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
   MICRORTI_TEST_FOMS="${CMAKE_CURRENT_SOURCE_DIR}/foms")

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
set(scenarios local leaked static namespace callback-evoked callback-immediate threads)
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

# The first federation of the README, and one participant alone in the chat, on the RTI inside the process.
if (TARGET hello)
   add_test(NAME example_hello COMMAND hello)
   set_tests_properties(example_hello PROPERTIES PASS_REGULAR_EXPRESSION "received: hello, federation")
   add_test(NAME example_chat COMMAND ${CMAKE_COMMAND} "-DCHAT=$<TARGET_FILE:chat>" -P
            "${CMAKE_CURRENT_SOURCE_DIR}/chat_test.cmake")
endif ()
