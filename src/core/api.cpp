// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The classes of the API that need no more than their constructors, the factory of RTI ambassadors, and the
// name of this RTI.

#include <memory>
#include <string>

#include <microrti_core.h>

#include <RTI/FederateAmbassador.h>
#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>
#include <RTI/RTIambassador.h>
#include <RTI/RTIambassadorFactory.h>
#include <RTI/Typedefs.h>

#include "core/ambassador.h"
#include "core/failure.h"
#include "core/process_end.h"
#include "foundation/text.h"

namespace rti1516_2025
{
   using namespace microrti::internal;

   // ---- The two ambassadors ----

   RTIambassador::RTIambassador() noexcept = default;
   RTIambassador::~RTIambassador() = default;

   FederateAmbassador::FederateAmbassador() = default;
   FederateAmbassador::~FederateAmbassador() noexcept = default;

   // ---- The types of RTI/Typedefs.h ----

   ConfigurationResult::ConfigurationResult()
      : configurationUsed(false), addressUsed(false), additionalSettingsResult(SETTINGS_IGNORED)
   {
   }

   ConfigurationResult::ConfigurationResult(bool usedConfiguration, bool usedAddress,
                                            AdditionalSettingsResultCode settingsResultCode,
                                            std::wstring const& text)
      : configurationUsed(usedConfiguration), addressUsed(usedAddress),
        additionalSettingsResult(settingsResultCode), message(text)
   {
   }

   FederateRestoreStatus::FederateRestoreStatus() : status(NO_RESTORE_IN_PROGRESS) {}

   FederateRestoreStatus::FederateRestoreStatus(FederateHandle const& preHandle, FederateHandle const& postHandle,
                                                RestoreStatus restoreStatus)
      : preRestoreHandle(preHandle), postRestoreHandle(postHandle), status(restoreStatus)
   {
   }

   FederationExecutionInformation::FederationExecutionInformation() = default;

   FederationExecutionInformation::FederationExecutionInformation(std::wstring const& federationName,
                                                                  std::wstring const& timeImplementation)
      : federationExecutionName(federationName), logicalTimeImplementationName(timeImplementation)
   {
   }

   FederationExecutionMemberInformation::FederationExecutionMemberInformation() = default;

   FederationExecutionMemberInformation::FederationExecutionMemberInformation(std::wstring const& name,
                                                                              std::wstring const& type)
      : federateName(name), federateType(type)
   {
   }

   // ---- RTI ambassadors ----

   RTIambassadorFactory::RTIambassadorFactory() = default;
   RTIambassadorFactory::~RTIambassadorFactory() noexcept = default;

   std::unique_ptr<RTIambassador> RTIambassadorFactory::createRTIambassador()
   {
      if (mrti_abi_version() != MRTI_ABI_VERSION) {
         // On Windows the core is a library of its own, which may be that of another version.
         throw RTIinternalError(L"the core of the library is of another version: interface " +
                                std::to_wstring(mrti_abi_version()) + L" instead of " +
                                std::to_wstring(MRTI_ABI_VERSION));
      }
      closeConnectionsAtExit();
      CoreBuffer failure;
      std::int64_t id = 0;
      check(mrti_ambassador_new(&id, failure.out()), failure);
      return std::unique_ptr<RTIambassador>(new Ambassador(id));
   }

   std::wstring rtiName()
   {
      return L"MicroRTI";
   }

   std::wstring rtiVersion()
   {
      CoreBuffer version;
      CoreBuffer failure;
      check(mrti_core_version(version.out(), failure.out()), failure);
      Octets const text = version.octets();
      return fromUtf8(reinterpret_cast<char const*>(text.data), text.size);
   }

}

namespace microrti
{
   namespace internal
   {
      // NullFederateAmbassador is all in its header. One made here puts its virtual table into the library, which
      // the classes federates derive from it may refer to.
      std::unique_ptr<rti1516_2025::FederateAmbassador> makeNullFederateAmbassador()
      {
         return std::unique_ptr<rti1516_2025::FederateAmbassador>(new rti1516_2025::NullFederateAmbassador());
      }
   }
}
