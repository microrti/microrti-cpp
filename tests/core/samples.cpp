// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/samples.h"

#include <map>

namespace tests
{
   using namespace microrti::internal;

#define E(name) Enumerator{static_cast<long>(rti1516_2025::name), #name}
#define ENUMERATORS(Type, ...)                                    \
   std::vector<Enumerator> const& enumerators(Type)               \
   {                                                              \
      static std::vector<Enumerator> const all = {__VA_ARGS__};   \
      return all;                                                 \
   }
   ENUMERATORS(OrderType, E(RECEIVE), E(TIMESTAMP))
   ENUMERATORS(ResignAction, E(UNCONDITIONALLY_DIVEST_ATTRIBUTES), E(DELETE_OBJECTS),
               E(CANCEL_PENDING_OWNERSHIP_ACQUISITIONS), E(DELETE_OBJECTS_THEN_DIVEST),
               E(CANCEL_THEN_DELETE_THEN_DIVEST), E(NO_ACTION))
   ENUMERATORS(RestoreFailureReason, E(RTI_UNABLE_TO_RESTORE), E(FEDERATE_REPORTED_FAILURE_DURING_RESTORE),
               E(FEDERATE_RESIGNED_DURING_RESTORE), E(RTI_DETECTED_FAILURE_DURING_RESTORE), E(RESTORE_ABORTED))
   ENUMERATORS(RestoreStatus, E(NO_RESTORE_IN_PROGRESS), E(FEDERATE_RESTORE_REQUEST_PENDING),
               E(FEDERATE_WAITING_FOR_RESTORE_TO_BEGIN), E(FEDERATE_PREPARED_TO_RESTORE), E(FEDERATE_RESTORING),
               E(FEDERATE_WAITING_FOR_FEDERATION_TO_RESTORE))
   ENUMERATORS(SaveFailureReason, E(RTI_UNABLE_TO_SAVE), E(FEDERATE_REPORTED_FAILURE_DURING_SAVE),
               E(FEDERATE_RESIGNED_DURING_SAVE), E(RTI_DETECTED_FAILURE_DURING_SAVE),
               E(SAVE_TIME_CANNOT_BE_HONORED), E(SAVE_ABORTED))
   ENUMERATORS(SaveStatus, E(NO_SAVE_IN_PROGRESS), E(FEDERATE_INSTRUCTED_TO_SAVE), E(FEDERATE_SAVING),
               E(FEDERATE_WAITING_FOR_FEDERATION_TO_SAVE))
   ENUMERATORS(ServiceGroup, E(FEDERATION_MANAGEMENT), E(DECLARATION_MANAGEMENT), E(OBJECT_MANAGEMENT),
               E(OWNERSHIP_MANAGEMENT), E(TIME_MANAGEMENT), E(DATA_DISTRIBUTION_MANAGEMENT), E(SUPPORT_SERVICES))
   ENUMERATORS(SynchronizationPointFailureReason, E(SYNCHRONIZATION_POINT_LABEL_NOT_UNIQUE),
               E(SYNCHRONIZATION_SET_MEMBER_NOT_JOINED))
   ENUMERATORS(AdditionalSettingsResultCode, E(SETTINGS_IGNORED), E(SETTINGS_FAILED_TO_PARSE), E(SETTINGS_APPLIED))
#undef ENUMERATORS
#undef E

   int& sampleVariant()
   {
      static int variant = 0;
      return variant;
   }

   std::string sayList(std::string const& field, std::vector<std::string> elements, bool sorted)
   {
      if (sorted) {
         std::sort(elements.begin(), elements.end());
      }
      std::string text = "{" + field + ": [";
      for (std::size_t i = 0; i < elements.size(); ++i) {
         text += (i == 0 ? "" : ", ") + elements[i];
      }
      return text + "]}";
   }

   namespace
   {
      template <class Map>
      std::string sayValues(Map const& values, std::string const& list, std::string const& handle)
      {
         std::vector<std::string> elements;
         for (auto const& value : values) {
            elements.push_back("{" + handle + ": " + say(value.first) + ", value: " + say(value.second) + "}");
         }
         return sayList(list, elements, true);
      }
   }

   std::string say(AttributeHandleValueMap const& values)
   {
      return sayValues(values, "attributeHandleValue", "attributeHandle");
   }

   std::string say(ParameterHandleValueMap const& values)
   {
      return sayValues(values, "parameterHandleValue", "parameterHandle");
   }

   std::string say(AttributeHandleSetRegionHandleSetPairVector const& pairs)
   {
      std::vector<std::string> elements;
      for (auto const& pair : pairs) {
         elements.push_back("{attributeSet: " + say(pair.first) + ", regionSet: " + say(pair.second) + "}");
      }
      return sayList("AttributeSetRegionSetPair", elements, false);
   }

   std::string say(RangeBounds const& bounds)
   {
      return "{lower: " + say(bounds.getLowerBound()) + ", upper: " + say(bounds.getUpperBound()) + "}";
   }

   std::string say(std::set<std::wstring> const& texts)
   {
      std::string all;
      for (std::wstring const& text : texts) {
         all += (all.empty() ? "" : ", ") + say(text);
      }
      return "[" + all + "]";
   }

   std::string say(FederationExecutionInformationVector const& report)
   {
      std::vector<std::string> elements;
      for (auto const& execution : report) {
         elements.push_back("{federationExecutionName: " + say(execution.federationExecutionName) +
                            ", logicalTimeImplementationName: " + say(execution.logicalTimeImplementationName) +
                            "}");
      }
      return sayList("federationExecutionInformation", elements, false);
   }

   std::string say(FederationExecutionMemberInformationVector const& report)
   {
      std::vector<std::string> elements;
      for (auto const& member : report) {
         elements.push_back("{federateName: " + say(member.federateName) +
                            ", federateType: " + say(member.federateType) + "}");
      }
      return sayList("federationExecutionMemberInformation", elements, false);
   }

   std::string say(FederateHandleSaveStatusPairVector const& statuses)
   {
      std::vector<std::string> elements;
      for (auto const& pair : statuses) {
         elements.push_back("{federateHandle: " + say(pair.first) + ", saveStatus: " + say(pair.second) + "}");
      }
      return sayList("federateHandleSaveStatusPair", elements, false);
   }

   std::string say(FederateRestoreStatusVector const& statuses)
   {
      std::vector<std::string> elements;
      for (auto const& status : statuses) {
         elements.push_back("{preRestoreHandle: " + say(status.preRestoreHandle) + ", postRestoreHandle: " +
                            say(status.postRestoreHandle) + ", restoreStatus: " + say(status.status) + "}");
      }
      return sayList("federateRestoreStatus", elements, false);
   }

   std::string say(RegionHandleSet const* conveyed)
   {
      if (conveyed == nullptr) {
         return "absent";
      }
      std::vector<std::string> regions;
      for (RegionHandle const& region : *conveyed) {
         std::vector<std::string> ranges;
         for (DimensionHandle const& dimension : conveyedDimensions(region)) {
            ranges.push_back("{dimensionHandle: " + say(dimension) +
                             ", rangeBounds: " + say(conveyedRangeBounds(region, dimension)) + "}");
         }
         regions.push_back(sayList("dimensionAndRange", ranges, true));
      }
      return sayList("conveyedRegions", regions, true);
   }

   Said inMessage(std::wstring const& module)
   {
      return Said{"{url: " + say(module) + "}"};
   }

   Said inMessage(std::vector<std::wstring> const& modules)
   {
      std::vector<std::string> elements;
      for (std::wstring const& module : modules) {
         elements.push_back(inMessage(module).text);
      }
      return Said{sayList("fomModule", elements, false)};
   }
}
