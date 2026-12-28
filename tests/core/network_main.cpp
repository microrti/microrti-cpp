// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The tests of the network need a server: without one the program says so and exits with 77, which ctest counts as
// skipped and not as passed.

#include <iostream>

#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#include "core/system.h"

int main(int argc, char** argv)
{
   if (tests::Server::binary().empty()) {
      std::cout << "skipped: no microrti server; set MICRORTI_BIN or build ../microrti" << std::endl;
      return 77;
   }
   return doctest::Context(argc, argv).run();
}
