// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A program that holds the static libraries, and is linked to a shared object that holds them too: each has a core of
// its own, so its own address schemes.

#include <MicroRTI/EmbeddedRti.h>
#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>

#include <dlfcn.h>

#include <cstdio>
#include <memory>

using namespace rti1516_2025;

// core_of_library.cpp. Whether an RTI is reached there at `lab:`.
extern "C" bool library_reaches_lab();

int main()
{
   microrti::EmbeddedRti rti;
   rti.registerScheme(L"lab");
   NullFederateAmbassador ambassador;
   std::unique_ptr<RTIambassador> const own = RTIambassadorFactory().createRTIambassador();
   own->connect(ambassador, HLA_EVOKED, RtiConfiguration::createConfiguration().withRtiAddress(L"lab:"));
   own->disconnect();
   if (library_reaches_lab())
   {
      std::fprintf(stderr, "core_of_program: the shared object and the program have one core\n");
      return 1;
   }
   if (dlsym(RTLD_DEFAULT, "mrti_abi_version") != nullptr)
   {
      std::fprintf(stderr, "core_of_program: the functions of a core are visible\n");
      return 1;
   }
   std::printf("core_of_program: each has its core\n");
   return 0;
}
