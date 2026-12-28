# Runs the chat with two lines of input on the RTI inside the process, and checks what it prints.
set(_input "${CMAKE_CURRENT_BINARY_DIR}/chat_input.txt")
file(WRITE "${_input}" "one\ntwo\n")
execute_process(COMMAND "${CHAT}" --name alice --rti embedded: --federation Room
   INPUT_FILE "${_input}" OUTPUT_VARIABLE _output ERROR_VARIABLE _error RESULT_VARIABLE _result TIMEOUT 60)
string(REPLACE "\r\n" "\n" _output "${_output}")
set(_expected "* alice joined Room at embedded:; type a line to say it, end the input to leave\n* left Room and closed the room\n")
if (NOT _result EQUAL 0 OR NOT _output STREQUAL _expected)
   message(FATAL_ERROR "exit ${_result}\n${_output}\n${_error}")
endif ()
execute_process(COMMAND "${CHAT}" --name ERROR_VARIABLE _error RESULT_VARIABLE _result)
if (NOT _result EQUAL 2 OR NOT _error MATCHES "^usage: ")
   message(FATAL_ERROR "exit ${_result} without a value for an option\n${_error}")
endif ()
