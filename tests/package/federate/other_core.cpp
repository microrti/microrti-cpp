// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A plug-in that shows the core of another version, as one linked to the static libraries of 0.1.0 or 0.1.1 does. The
// function that tells the version is enough: a library that calls it here in the place of its own refuses to work.

extern "C" __attribute__((visibility("default"))) unsigned mrti_abi_version()
{
   return 0;
}
