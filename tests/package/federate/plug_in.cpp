// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The federate of a plug-in: it reaches an RTI of its own and the one at `embedded:`, and gets a callback of each.

#include <MicroRTI/EmbeddedRti.h>
#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>

#include <cstdio>
#include <memory>
#include <string>

using namespace rti1516_2025;

namespace
{
   class Ambassador : public NullFederateAmbassador
   {
   public:
      void reportFederationExecutions(FederationExecutionInformationVector const&) override
      {
         ++reports;
      }

      int reports = 0;
   };

   bool isServed(std::unique_ptr<RTIambassador> const& rti, std::wstring const& address)
   {
      Ambassador ambassador;
      rti->connect(ambassador, HLA_EVOKED, RtiConfiguration::createConfiguration().withRtiAddress(address));
      rti->listFederationExecutions();
      for (int i = 0; i < 60 && ambassador.reports == 0; ++i)
      {
         rti->evokeCallback(1.0);
      }
      rti->disconnect();
      return ambassador.reports == 1;
   }
}

extern "C" __attribute__((visibility("default"))) bool plug_in()
{
   try
   {
      microrti::EmbeddedRti const own;
      return isServed(own.createRTIambassador(), L"") &&
             isServed(RTIambassadorFactory().createRTIambassador(), L"embedded:");
   }
   catch (Exception const& e)
   {
      std::wstring const text = e.name() + L": " + e.what();
      std::fprintf(stderr, "plug_in: %s\n", std::string(text.begin(), text.end()).c_str());
      return false;
   }
}
