// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A federate with the standard API alone: it creates a federation execution on the RTI inside the process, joins
// it and advances its logical time. Usage: federate <FOM module>

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>
#include <RTI/time/HLAinteger64Time.h>

#include <cstdio>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>

using namespace rti1516_2025;

namespace
{
   class Ambassador : public NullFederateAmbassador
   {
   public:
      void timeAdvanceGrant(LogicalTime const& time) override
      {
         // The class of a time is the same in the library and in the program.
         granted = dynamic_cast<HLAinteger64Time const&>(time).getTime();
         name = time.implementationName();
      }

      Integer64 granted = 0;
      std::wstring name;
   };

   std::string narrow(std::wstring const& text)
   {
      return std::string(text.begin(), text.end());
   }

   void run(std::wstring const& fomModule)
   {
      RTIambassadorFactory factory;
      std::unique_ptr<RTIambassador> rti = factory.createRTIambassador();
      Ambassador ambassador;
      rti->connect(ambassador, HLA_EVOKED, RtiConfiguration::createConfiguration().withRtiAddress(L"embedded:"));

      // An exception goes from the library to the program with its type.
      try
      {
         rti->joinFederationExecution(L"package", L"Nowhere");
         throw std::runtime_error("joined a federation execution that does not exist");
      }
      catch (FederationExecutionDoesNotExist const& e)
      {
         std::printf("federate: %s\n", narrow(e.name()).c_str());
      }

      rti->createFederationExecution(L"Package", fomModule, L"HLAinteger64Time");
      rti->joinFederationExecution(L"package", L"Package");
      rti->timeAdvanceRequest(HLAinteger64Time(5));
      while (ambassador.granted == 0)
      {
         rti->evokeCallback(1.0);
      }
      std::printf("federate: granted %lld of %s\n", static_cast<long long>(ambassador.granted),
         narrow(ambassador.name).c_str());
      rti->resignFederationExecution(NO_ACTION);
      rti->destroyFederationExecution(L"Package");
      rti->disconnect();
   }
}

int main(int argc, char** argv)
{
   if (argc != 2)
   {
      std::fprintf(stderr, "usage: federate <FOM module>\n");
      return 2;
   }
   try
   {
      std::string const path(argv[1]);
      run(std::wstring(path.begin(), path.end()));
      return 0;
   }
   catch (Exception const& e)
   {
      std::fprintf(stderr, "federate: %s: %s\n", narrow(e.name()).c_str(), narrow(e.what()).c_str());
   }
   catch (std::exception const& e)
   {
      std::fprintf(stderr, "federate: %s\n", e.what());
   }
   return 1;
}
