# The two ambassadors on the core: the wire format, the handles, the services, the callbacks, the embedded RTI.
# services.cpp, callbacks.cpp, enums.h, enums.cpp and service_declarations.inc are made by tools/gen_cpp.py.
microrti_add_part(core
   ambassador.cpp
   api.cpp
   callback_failure.cpp
   callbacks.cpp
   codec.cpp
   conveyed_region.cpp
   delivery.cpp
   embedded.cpp
   enums.cpp
   failure.cpp
   federate_gate.cpp
   fom_modules.cpp
   handles.cpp
   process_end.cpp
   services.cpp
   wire.cpp)
target_include_directories(microrti_core PRIVATE "${PROJECT_SOURCE_DIR}/native/include")
