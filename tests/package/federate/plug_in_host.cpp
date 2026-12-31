// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A program that knows nothing of MicroRTI, and loads plug-ins in this order with RTLD_GLOBAL: the functions each one
// shows go before those of the next. Usage: plug_in_host [<other_core>] <plug_in>

#include <dlfcn.h>

#include <cstdio>

int main(int argc, char** argv)
{
   for (int i = 1; i < argc; ++i)
   {
      void* const before = dlsym(RTLD_DEFAULT, "mrti_abi_version");
      void* const object = dlopen(argv[i], RTLD_NOW | RTLD_GLOBAL);
      if (object == nullptr)
      {
         std::fprintf(stderr, "plug_in_host: %s\n", dlerror());
         return 1;
      }
      void* const shown = dlsym(RTLD_DEFAULT, "mrti_abi_version");
      void* const plugIn = dlsym(object, "plug_in");
      if (plugIn == nullptr)
      {
         if (shown == nullptr)
         {
            std::fprintf(stderr, "plug_in_host: the other core is not visible: nothing is tried\n");
            return 1;
         }
         continue;
      }
#ifdef __ELF__
      // On macOS each object remembers where it found a function, and none is mistaken for another.
      if (shown != before)
      {
         std::fprintf(stderr, "plug_in_host: the plug-in shows the functions of its core to the others\n");
         return 1;
      }
#endif
      if (!reinterpret_cast<bool (*)()>(plugIn)())
      {
         std::fprintf(stderr, "plug_in_host: the plug-in does not work\n");
         return 1;
      }
      std::printf("plug_in_host: the plug-in works\n");
   }
   return argc > 1 ? 0 : 2;
}
