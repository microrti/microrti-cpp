# test_core: the public API, linked to the three libraries like a federate, on the embedded RTI.
microrti_add_api_test(test_core SOURCES
   slice_test.cpp)
target_compile_definitions(test_core PRIVATE
   MICRORTI_TEST_FOMS="${CMAKE_CURRENT_SOURCE_DIR}/foms")
