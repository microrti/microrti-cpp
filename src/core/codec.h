// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The types of the API as fields of the messages of datatypes.proto, and back. The generated services and
// callbacks are made of these functions.
#pragma once

#include <set>
#include <string>
#include <tuple>
#include <utility>

#include <RTI/RangeBounds.h>
#include <RTI/Typedefs.h>
#include <RTI/VariableLengthData.h>

#include "core/handles.h"
#include "core/wire.h"

namespace microrti
{
   namespace internal
   {
      // ---- Writing ----

      inline Octets octetsOf(rti1516_2025::VariableLengthData const& data)
      {
         return Octets(data.data(), data.size());
      }

      // A handle, a logical time or an interval: a message with the octets as its field 1. An invalid handle is
      // one without octets, which the RTI refuses.
      void writeData(Writer& writer, int field, Octets octets);

      template <class H>
      void writeHandle(Writer& writer, int field, H const& handle)
      {
         writeData(writer, field, octetsOf(handle));
      }

      template <class Set>
      void writeHandleSet(Writer& writer, int field, Set const& handles)
      {
         std::size_t const set = writer.begin(field);
         for (auto const& handle : handles) {
            writeHandle(writer, 1, handle);
         }
         writer.end(set);
      }

      template <class Map>
      void writeHandleValueMap(Writer& writer, int field, Map const& values)
      {
         std::size_t size = 0;
         for (auto const& value : values) {
            size += value.second.size();
         }
         writer.expect(size);
         std::size_t const map = writer.begin(field);
         for (auto const& value : values) {
            std::size_t const pair = writer.begin(1);
            writeHandle(writer, 1, value.first);
            writer.octets(2, octetsOf(value.second));
            writer.end(pair);
         }
         writer.end(map);
      }

      void writeRegionPairs(Writer& writer, int field,
                            rti1516_2025::AttributeHandleSetRegionHandleSetPairVector const& pairs);

      void writeTexts(Writer& writer, int field, std::set<std::wstring> const& texts);

      // Range bounds are 32-bit unsigned numbers on the Federate Protocol, `unsigned long` in the API. Bounds that
      // do not fit are invalid for any dimension, but every other exception of Set Range Bounds has precedence
      // (10.28.5, 1.6), and only the RTI knows whether one applies: they are sent as a range that is invalid for
      // any dimension as well, its lower bound above its upper bound.
      void writeRangeBounds(Writer& writer, int field, rti1516_2025::RangeBounds const& bounds);
      bool fitsTheProtocol(rti1516_2025::RangeBounds const& bounds);
      std::wstring describe(rti1516_2025::RangeBounds const& bounds);

      // ---- Reading ----

      // The octets of a handle, a logical time or an interval.
      Octets readData(Reader message);

      template <class H>
      H readHandle(Reader message)
      {
         return makeHandle<H>(readData(message));
      }

      template <class Set>
      Set readHandleSet(Reader message)
      {
         Set handles;
         while (int const field = message.next()) {
            if (field == 1) {
               handles.insert(readHandle<typename Set::value_type>(message.message()));
            } else {
               message.skip();
            }
         }
         return handles;
      }

      template <class Map>
      Map readHandleValueMap(Reader message)
      {
         Map values;
         while (int const field = message.next()) {
            if (field != 1) {
               message.skip();
               continue;
            }
            Reader pair = message.message();
            typename Map::key_type handle;
            Octets value;
            while (int const part = pair.next()) {
               if (part == 1) {
                  handle = readHandle<typename Map::key_type>(pair.message());
               } else if (part == 2) {
                  value = pair.octets();
               } else {
                  pair.skip();
               }
            }
            // The RTI sends the handles in their order: the place is found at once.
            auto const place = values.emplace_hint(values.end(), std::piecewise_construct,
                                                   std::forward_as_tuple(handle), std::forward_as_tuple());
            // A copy, though the message outlives the callback and its octets could be lent. They lie at any
            // address there. No alignment is promised (12.12.6.4), but there are federates that cast `data()` to a
            // type of theirs, which the copy makes safe, and only large values would gain from lending.
            place->second.setData(value.data, value.size);
         }
         return values;
      }

      inline rti1516_2025::VariableLengthData makeData(Octets octets)
      {
         return rti1516_2025::VariableLengthData(octets.data, octets.size);
      }

      rti1516_2025::RangeBounds readRangeBounds(Reader message);
      // The regions conveyed with a callback (9.1.7), as handles the library makes (see conveyed_region.h).
      rti1516_2025::RegionHandleSet readConveyedRegions(Reader message);
      rti1516_2025::FederationExecutionInformationVector readFederationExecutions(Reader message);
      rti1516_2025::FederationExecutionMemberInformationVector readFederationExecutionMembers(Reader message);
      rti1516_2025::FederateHandleSaveStatusPairVector readSaveStatuses(Reader message);
      rti1516_2025::FederateRestoreStatusVector readRestoreStatuses(Reader message);
      rti1516_2025::ConfigurationResult readConfigurationResult(Reader message);

      // ---- Reading the results of services: the field 1 of a response ----

      bool resultBoolean(Reader response);
      std::uint32_t resultUint32(Reader response);
      double resultFloat64(Reader response);
      int resultNumber(Reader response);
      std::wstring resultText(Reader response);
      // A result that is a message; a WireError without it.
      Reader resultMessage(Reader response);

      // The handle of a MessageRetractionReturn; the invalid handle when the message cannot be retracted.
      rti1516_2025::MessageRetractionHandle readMessageRetraction(Reader message);

      // A TimeQueryReturn: false when the time is not defined, else its octets.
      bool readTimeQuery(Reader message, Octets& time);
   }
}
