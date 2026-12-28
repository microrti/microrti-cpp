# The examples: with the library, or alone against an installed one:
#    cmake -S examples -B build-examples -DCMAKE_PREFIX_PATH=<where MicroRTI is installed>
cmake_minimum_required(VERSION 3.19)

if (NOT TARGET MicroRTI::rti)
   project(microrti-examples LANGUAGES CXX)
   find_package(MicroRTI REQUIRED)
endif ()
find_package(Threads REQUIRED)

foreach (example hello chat)
   add_executable(${example} ${example}/${example}.cpp)
   set_target_properties(${example} PROPERTIES CXX_STANDARD 14 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
   # A federate links to the three libraries of the standard API.
   target_link_libraries(${example} PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer)
endforeach ()

# The chat reads its input on a thread, and finds its FOM module in the sources unless --fom names another one.
target_link_libraries(chat PRIVATE Threads::Threads)
target_compile_definitions(chat PRIVATE CHAT_FOM="${CMAKE_CURRENT_SOURCE_DIR}/chat/Chat.xml")
