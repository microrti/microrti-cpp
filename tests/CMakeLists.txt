# One executable per directory, each a test of ctest. `<executable> --test-case=<pattern>` runs some cases.
add_library(microrti_test_main INTERFACE)
target_sources(microrti_test_main INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")

add_subdirectory(foundation)
add_subdirectory(time)
add_subdirectory(encoding)
add_subdirectory(core)
add_subdirectory(native)
add_subdirectory(package)
