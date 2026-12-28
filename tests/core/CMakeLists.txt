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

# The first federation of the README, and one participant alone in the chat, on the RTI inside the process.
if (TARGET hello)
   add_test(NAME example_hello COMMAND hello)
   set_tests_properties(example_hello PROPERTIES PASS_REGULAR_EXPRESSION "received: hello, federation")
   add_test(NAME example_chat COMMAND ${CMAKE_COMMAND} "-DCHAT=$<TARGET_FILE:chat>" -P
            "${CMAKE_CURRENT_SOURCE_DIR}/chat_test.cmake")
endif ()
