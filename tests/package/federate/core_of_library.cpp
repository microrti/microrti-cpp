// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The shared object of core_of_program.cpp.

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>

#include <memory>

using namespace rti1516_2025;

namespace
{
   void reach(std::wstring const& address)
   {
      NullFederateAmbassador ambassador;
      std::unique_ptr<RTIambassador> const rti = RTIambassadorFactory().createRTIambassador();
      rti->connect(ambassador, HLA_EVOKED, RtiConfiguration::createConfiguration().withRtiAddress(address));
      rti->disconnect();
   }
}

extern "C" __attribute__((visibility("default"))) bool library_reaches_lab()
{
   // It works: a scheme it does not know is then what makes the other one fail.
   reach(L"embedded:");
   try
   {
      reach(L"lab:");
      return true;
   }
   catch (ConnectionFailed const&)
   {
      return false;
   }
}
