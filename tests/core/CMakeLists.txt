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
   time_library.cpp
   wire_test.cpp)
target_link_libraries(test_core_parts PRIVATE microrti_core_c)
target_compile_definitions(test_core_parts PRIVATE MICRORTI_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# test_core: the public API, linked to the three libraries like a federate, on the RTI inside the process.
microrti_add_api_test(test_core SOURCES
   embedded_test.cpp
   federate.cpp
   federation_test.cpp
   fom_designator_test.cpp
   slice_test.cpp
   system.cpp)

# test_core_network: the same API on a server in a process of its own. It has its own `main`, which exits with 77
# when there is no server: ctest then says "Skipped".
add_executable(test_core_network federate.cpp network_main.cpp network_test.cpp system.cpp)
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
set_tests_properties(test_core_parts test_core test_core_network PROPERTIES TIMEOUT 600)

# The first federation of the README, and one participant alone in the chat, on the RTI inside the process.
if (TARGET hello)
   add_test(NAME example_hello COMMAND hello)
   set_tests_properties(example_hello PROPERTIES PASS_REGULAR_EXPRESSION "received: hello, federation")
   add_test(NAME example_chat COMMAND ${CMAKE_COMMAND} "-DCHAT=$<TARGET_FILE:chat>" -P
            "${CMAKE_CURRENT_SOURCE_DIR}/chat_test.cmake")
endif ()
