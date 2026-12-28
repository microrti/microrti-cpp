The core of MicroRTI for C++, behind a C interface (microrti_core.h). The libraries of this archive hold it
already: this directory is for a compiler they do not suit. The name of a library ends with the oldest compiler it
serves: gcc8 is for GCC 8 and later, vc143 for Visual Studio 2022 and later, clang17 for Xcode 16.4 and later.

With the C++ sources of the same version (https://github.com/microrti/microrti-cpp), and no Rust:

   cmake -S microrti-cpp -B build -DMICRORTI_CORE_LIBRARY=<this directory>/libmicrorti_core.a
   cmake --build build
   cmake --install build --prefix <directory>

On Windows the core is microrti_core.dll, with microrti_core.dll.lib next to it.
