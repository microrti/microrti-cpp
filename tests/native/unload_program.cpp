// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// `unload_program <library>` loads a library that holds the core, uses it, and closes it with everything
// still alive: neither that nor the end of the process may crash or block.

#include <dlfcn.h>

#include <chrono>
#include <cstdio>
#include <thread>

int main(int count, char** arguments)
{
   if (count != 2) {
      return 2;
   }
   for (int round = 0; round < 3; ++round) {
      void* const library = dlopen(arguments[1], RTLD_NOW | RTLD_LOCAL);
      if (library == nullptr) {
         std::fprintf(stderr, "%s\n", dlerror());
         return 3;
      }
      void* const symbol = dlsym(library, "use_the_core");
      if (symbol == nullptr || reinterpret_cast<unsigned long (*)()>(symbol)() == 0) {
         return 4;
      }
      if (dlclose(library) != 0) {
         return 5;
      }
      // The threads of the core go on for a while.
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
   }
   return 0;
}
