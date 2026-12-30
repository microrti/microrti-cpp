microrti_add_part_test(test_encoding PARTS foundation time encoding SOURCES
   arrays_test.cpp
   checks.cpp
   described_elements_test.cpp
   described_values.cpp
   fixed_record_test.cpp
   hostile_input_test.cpp
   logical_times_test.cpp
   opaque_data_test.cpp
   prototypes_test.cpp
   random_elements_test.cpp
   real_times_test.cpp
   rust_vectors_test.cpp
   simple_elements_test.cpp
   strings_test.cpp
   variant_records_test.cpp)
target_compile_definitions(test_encoding PRIVATE
   MICRORTI_RUST_VECTORS="${CMAKE_CURRENT_SOURCE_DIR}/rust-vectors.txt")
