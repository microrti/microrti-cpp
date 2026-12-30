# The core behind its C interface alone: no part of the library is linked.
enable_language(C)

add_executable(test_native
   ambassador_test.cpp
   c_program.c
   circle_test.cpp
   embedded_test.cpp
   interface_test.cpp
   lifetime_test.cpp
   released_test.cpp
   $<TARGET_PROPERTY:microrti_test_main,INTERFACE_SOURCES>)
microrti_compile_settings(test_native)
set_target_properties(test_native PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_definitions(test_native PRIVATE
   "MICRORTI_NATIVE_DIR=\"${MICRORTI_NATIVE_DIR}\""
   "MICRORTI_RELEASED_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/released\"")
target_include_directories(test_native SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/tests/third_party")
target_link_libraries(test_native PRIVATE microrti_core_c Threads::Threads)
add_test(NAME test_native COMMAND test_native)
set_tests_properties(test_native PROPERTIES TIMEOUT 900 FAIL_REGULAR_EXPRESSION "panicked")

# The end of the process, one scenario per process. A panic of the core is a failure even when it is caught.
add_executable(native_exit_program exit_program.cpp)
microrti_compile_settings(native_exit_program)
target_link_libraries(native_exit_program PRIVATE microrti_core_c Threads::Threads)
if (MSVC)
   # A destructor that does not return (4722): the verdict of the program is its last act.
   target_compile_options(native_exit_program PRIVATE /wd4722)
endif ()
foreach (scenario static first-use services nothing-freed callback-evoked callback-immediate other-thread)
   add_test(NAME test_native_exit_${scenario} COMMAND native_exit_program ${scenario})
   set_tests_properties(test_native_exit_${scenario} PROPERTIES
      TIMEOUT 120
      FAIL_REGULAR_EXPRESSION "panicked")
endforeach ()

if (WIN32)
   add_library(native_free_library_module MODULE free_library_module.cpp)
   microrti_compile_settings(native_free_library_module)
   target_link_libraries(native_free_library_module PRIVATE microrti_core_c Threads::Threads)
   add_executable(native_free_library_program free_library_program.cpp)
   microrti_compile_settings(native_free_library_program)
   add_test(NAME test_native_free_library
      COMMAND native_free_library_program $<TARGET_FILE:native_free_library_module>)
   set_tests_properties(test_native_free_library PROPERTIES TIMEOUT 120 FAIL_REGULAR_EXPRESSION "panicked")
endif ()

if (UNIX)
   add_library(native_unload_module MODULE unload_module.cpp)
   microrti_compile_settings(native_unload_module)
   target_link_libraries(native_unload_module PRIVATE microrti_core_c Threads::Threads)
   if (NOT APPLE)
      # What the header asks of the library that holds the core.
      target_link_options(native_unload_module PRIVATE "LINKER:-z,nodelete")
   endif ()
   add_executable(native_unload_program unload_program.cpp)
   microrti_compile_settings(native_unload_program)
   target_link_libraries(native_unload_program PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
   add_test(NAME test_native_unload COMMAND native_unload_program $<TARGET_FILE:native_unload_module>)
   set_tests_properties(test_native_unload PROPERTIES TIMEOUT 120 FAIL_REGULAR_EXPRESSION "panicked")
endif ()
