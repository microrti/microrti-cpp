// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Values of the types of the API for the tests on the scripted link, and the text form of such values: `say`
// writes a value as Schema::show writes the message that carries it.
#pragma once

#include <algorithm>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <RTI/Enums.h>
#include <RTI/RangeBounds.h>
#include <RTI/Typedefs.h>
#include <RTI/time/HLAinteger64Interval.h>
#include <RTI/time/HLAinteger64Time.h>

#include "core/conveyed_region.h"
#include "core/handles.h"
#include "core/schema.h"
#include "foundation/text.h"

namespace tests
{
   using namespace rti1516_2025;

   // ---- say ----

   // A text that is its own form.
   struct Said
   {
      std::string text;
   };

   inline std::string say(Said const& said)
   {
      return said.text;
   }
   inline std::string say(std::wstring const& text)
   {
      return quoted(microrti::internal::toUtf8(text));
   }
   inline std::string say(VariableLengthData const& data)
   {
      return hex(std::string(static_cast<char const*>(data.data()), data.size()));
   }
   inline std::string say(bool value)
   {
      return value ? "true" : "false";
   }
   inline std::string say(unsigned long value)
   {
      return std::to_string(value);
   }
   inline std::string say(double value)
   {
      std::ostringstream stream;
      stream << value;
      return stream.str();
   }

   // The enumerators have the same names in the API and in datatypes.proto.
   struct Enumerator
   {
      long value;
      char const* name;
   };
   std::vector<Enumerator> const& enumerators(OrderType);
   std::vector<Enumerator> const& enumerators(ResignAction);
   std::vector<Enumerator> const& enumerators(RestoreFailureReason);
   std::vector<Enumerator> const& enumerators(RestoreStatus);
   std::vector<Enumerator> const& enumerators(SaveFailureReason);
   std::vector<Enumerator> const& enumerators(SaveStatus);
   std::vector<Enumerator> const& enumerators(ServiceGroup);
   std::vector<Enumerator> const& enumerators(SynchronizationPointFailureReason);
   std::vector<Enumerator> const& enumerators(AdditionalSettingsResultCode);

   template <class E>
   auto say(E value) -> decltype(enumerators(value), std::string())
   {
      for (Enumerator const& enumerator : enumerators(value)) {
         if (enumerator.value == static_cast<long>(value)) {
            return enumerator.name;
         }
      }
      return "not an enumerator";
   }

   template <class Handle>
   auto say(Handle const& handle) -> decltype(handle.isValid(), handle.encodedLength(), std::string())
   {
      return handle.isValid() ? "{data: " + say(handle.encode()) + "}" : "absent";
   }

   inline std::string say(LogicalTime const& time)
   {
      return "{data: " + say(time.encode()) + "}";
   }
   inline std::string say(LogicalTimeInterval const& interval)
   {
      return "{data: " + say(interval.encode()) + "}";
   }

   // `{field: [elements]}`, the elements of a set in the order of their texts.
   std::string sayList(std::string const& field, std::vector<std::string> elements, bool sorted);

#define MICRORTI_SAY_HANDLES(Set, field)                              \
   inline std::string say(Set const& handles)                         \
   {                                                                  \
      std::vector<std::string> elements;                              \
      for (auto const& handle : handles) {                            \
         elements.push_back(say(handle));                             \
      }                                                               \
      return sayList(field, elements, true);                          \
   }
   MICRORTI_SAY_HANDLES(AttributeHandleSet, "attributeHandle")
   MICRORTI_SAY_HANDLES(InteractionClassHandleSet, "interactionClassHandle")
   MICRORTI_SAY_HANDLES(FederateHandleSet, "federateHandle")
   MICRORTI_SAY_HANDLES(DimensionHandleSet, "dimensionHandle")
   MICRORTI_SAY_HANDLES(RegionHandleSet, "regionHandle")
#undef MICRORTI_SAY_HANDLES

   std::string say(AttributeHandleValueMap const& values);
   std::string say(ParameterHandleValueMap const& values);
   std::string say(AttributeHandleSetRegionHandleSetPairVector const& pairs);
   std::string say(RangeBounds const& bounds);
   std::string say(std::set<std::wstring> const& texts);
   std::string say(FederationExecutionInformationVector const& report);
   std::string say(FederationExecutionMemberInformationVector const& report);
   std::string say(FederateHandleSaveStatusPairVector const& statuses);
   std::string say(FederateRestoreStatusVector const& statuses);
   // The regions conveyed with a callback: their ranges, not their handles.
   std::string say(RegionHandleSet const* conveyed);
   // A callback without a retraction handle gives a null pointer, never one to an invalid handle.
   inline std::string say(MessageRetractionHandle const* retraction)
   {
      if (retraction == nullptr) {
         return "absent";
      }
      return retraction->isValid() ? say(*retraction) : "a pointer to an invalid handle";
   }

   // ---- Samples ----

   // Which enumerators and truth values the samples have: from 0 on, every value comes up.
   int& sampleVariant();

   template <class T>
   struct Sample;

   // The value of the parameter at this place of a service.
   template <class T>
   auto sample(int place) -> decltype(Sample<T>::make(place))
   {
      return Sample<T>::make(place);
   }

   template <class H>
   H sampleHandle(int place)
   {
      std::string const octets = std::string("handle\0", 7) + std::to_string(place);
      return microrti::internal::makeHandle<H>(microrti::internal::Octets(octets));
   }

#define MICRORTI_SAMPLE(Type, expression)     \
   template <>                                \
   struct Sample<Type>                        \
   {                                          \
      static Type make(int place)             \
      {                                       \
         return expression;                   \
      }                                       \
   };
#define MICRORTI_SAMPLE_HANDLE(Kind) MICRORTI_SAMPLE(Kind, sampleHandle<Kind>(place))
   MICRORTI_HANDLES(MICRORTI_SAMPLE_HANDLE)
#undef MICRORTI_SAMPLE_HANDLE
   MICRORTI_SAMPLE(AttributeHandleSet,
                   (AttributeHandleSet{sampleHandle<AttributeHandle>(place), sampleHandle<AttributeHandle>(100)}))
   MICRORTI_SAMPLE(InteractionClassHandleSet,
                   (InteractionClassHandleSet{sampleHandle<InteractionClassHandle>(place),
                                              sampleHandle<InteractionClassHandle>(100)}))
   MICRORTI_SAMPLE(FederateHandleSet,
                   (FederateHandleSet{sampleHandle<FederateHandle>(place), sampleHandle<FederateHandle>(100)}))
   MICRORTI_SAMPLE(DimensionHandleSet,
                   (DimensionHandleSet{sampleHandle<DimensionHandle>(place), sampleHandle<DimensionHandle>(100)}))
   MICRORTI_SAMPLE(RegionHandleSet,
                   (RegionHandleSet{sampleHandle<RegionHandle>(place), sampleHandle<RegionHandle>(100)}))
   MICRORTI_SAMPLE(std::wstring, L"text \u00E9\u20AC " + std::to_wstring(place))
   MICRORTI_SAMPLE(std::set<std::wstring>, (std::set<std::wstring>{L"one", L"two \u00E9" + std::to_wstring(place)}))
   MICRORTI_SAMPLE(VariableLengthData, VariableLengthData("\0tag\xFF", 4 + (place > 0 ? 1 : 0)))
   MICRORTI_SAMPLE(bool, (sampleVariant() + place) % 2 == 0)
   MICRORTI_SAMPLE(RangeBounds, RangeBounds(static_cast<unsigned long>(place), 0xFFFFFFFF))
#undef MICRORTI_SAMPLE

   template <class Map>
   Map sampleValues(int place)
   {
      Map values;
      values[sampleHandle<typename Map::key_type>(place)] = VariableLengthData("value\0", 6);
      values[sampleHandle<typename Map::key_type>(100)] = VariableLengthData();
      return values;
   }
   template <>
   struct Sample<AttributeHandleValueMap>
   {
      static AttributeHandleValueMap make(int place)
      {
         return sampleValues<AttributeHandleValueMap>(place);
      }
   };
   template <>
   struct Sample<ParameterHandleValueMap>
   {
      static ParameterHandleValueMap make(int place)
      {
         return sampleValues<ParameterHandleValueMap>(place);
      }
   };
   template <>
   struct Sample<AttributeHandleSetRegionHandleSetPairVector>
   {
      static AttributeHandleSetRegionHandleSetPairVector make(int place)
      {
         AttributeHandleSetRegionHandleSetPairVector pairs;
         pairs.emplace_back(sample<AttributeHandleSet>(place), sample<RegionHandleSet>(place));
         pairs.emplace_back(sample<AttributeHandleSet>(place + 1), RegionHandleSet());
         return pairs;
      }
   };
   template <>
   struct Sample<LogicalTime>
   {
      static HLAinteger64Time make(int place)
      {
         return HLAinteger64Time(0x1000 + place);
      }
   };
   template <>
   struct Sample<LogicalTimeInterval>
   {
      static HLAinteger64Interval make(int place)
      {
         return HLAinteger64Interval(0x2000 + place);
      }
   };
#define MICRORTI_SAMPLE_ENUM(Type)                                                                       \
   template <>                                                                                           \
   struct Sample<Type>                                                                                   \
   {                                                                                                     \
      static Type make(int)                                                                              \
      {                                                                                                  \
         auto const& all = enumerators(Type());                                                          \
         return static_cast<Type>(all[static_cast<std::size_t>(sampleVariant()) % all.size()].value);    \
      }                                                                                                  \
   };
   MICRORTI_SAMPLE_ENUM(OrderType)
   MICRORTI_SAMPLE_ENUM(ResignAction)
   MICRORTI_SAMPLE_ENUM(ServiceGroup)
#undef MICRORTI_SAMPLE_ENUM

   // Designators of FOM modules the RTI reads itself, and the messages they become.
   inline std::wstring sampleModule(int place)
   {
      return L"http://modules.example/" + std::to_wstring(place) + L".xml";
   }
   inline std::vector<std::wstring> sampleModules(int place)
   {
      // Not in alphabetical order: the order of the modules counts.
      return {sampleModule(place + 2), sampleModule(place)};
   }
   Said inMessage(std::wstring const& module);
   Said inMessage(std::vector<std::wstring> const& modules);
}
