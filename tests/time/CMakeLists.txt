microrti_add_part_test(test_time PARTS foundation time SOURCES
   authorization_test.cpp
   common_test.cpp
   float64_test.cpp
   integer64_test.cpp
   vectors_test.cpp)
target_compile_definitions(test_time PRIVATE
   MICRORTI_TIME_VECTORS="${CMAKE_CURRENT_SOURCE_DIR}/rust-vectors.txt")
