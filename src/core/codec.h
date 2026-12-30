// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The types of the API as fields of the messages of datatypes.proto, and back. The generated services and
// callbacks are made of these functions.
#pragma once

#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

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

      // The content of a set of handles.
      template <class Set>
      void writeHandles(Writer& writer, Set const& handles)
      {
         for (auto const& handle : handles) {
            writeHandle(writer, 1, handle);
         }
      }

      template <class Set>
      void writeHandleSet(Writer& writer, int field, Set const& handles)
      {
         std::size_t const set = writer.begin(field);
         writeHandles(writer, handles);
         writer.end(set);
      }

      template <class Map>
      void writeHandleValueMap(Writer& writer, int field, Map const& values)
      {
         std::size_t size = 0;
         for (auto const& value : values) {
            size += value.second.size() < LENT_FROM ? value.second.size() : 0;
         }
         writer.expect(size);
         std::size_t const map = writer.begin(field);
         for (auto const& value : values) {
            std::size_t const pair = writer.begin(1);
            writeHandle(writer, 1, value.first);
            writer.lentOctets(2, octetsOf(value.second));
            writer.end(pair);
         }
         writer.end(map);
      }

      // The values of a map as the core takes them for a service: it reads the octets where they are, so the map must
      // stay as it is meanwhile.
      class LentValues
      {
      public:
         template <class Map>
         explicit LentValues(Map const& values) : _count(values.size())
         {
            if (_count > FEW) {
               _many.resize(_count);
            }
            mrti_pair* pair = _count > FEW ? _many.data() : _few;
            for (auto const& value : values) {
               *pair++ = mrti_pair{where(octetsOf(value.first)), where(octetsOf(value.second))};
            }
         }
         LentValues(LentValues const&) = delete;
         LentValues& operator=(LentValues const&) = delete;

         // A message with these values, valid as long as they are.
         mrti_message with(Octets subject, Octets tag, Octets time = Octets(), Octets regions = Octets()) const
         {
            mrti_pair const* const pairs = _count > FEW ? _many.data() : _few;
            return mrti_message{where(subject), pairs, _count, where(tag), where(time), where(regions)};
         }

      private:
         static mrti_bytes where(Octets octets)
         {
            return mrti_bytes{octets.data, octets.size};
         }

         // Most messages have no more: they take no allocation.
         enum : std::size_t
         {
            FEW = 8
         };
         std::size_t const _count;
         mrti_pair _few[FEW];
         std::vector<mrti_pair> _many;
      };

      // What a service that takes nothing but a time gives the core.
      inline mrti_message timeAlone(Octets time)
      {
         mrti_message message{};
         message.time = mrti_bytes{time.data, time.size};
         return message;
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

      // Makes `data` a value the federate gets with a callback. A large one is lent, for the message outlives the
      // callback, but only if it lies where any type may: no alignment is promised (12.12.6.4), and yet there are
      // federates that cast `data()` to a type of theirs. So does one that the core has in an allocation of its
      // own; one that is a part of what came from the network is copied, and so is a small one.
      void receive(rti1516_2025::VariableLengthData& data, Octets value);

      // Adds a pair to the values a federate gets with a callback.
      template <class Map>
      void receive(Map& values, Octets handle, Octets value)
      {
         // The RTI sends the handles in their order: the place is found at once.
         auto const place =
            values.emplace_hint(values.end(), std::piecewise_construct,
                                std::forward_as_tuple(makeHandle<typename Map::key_type>(handle)),
                                std::forward_as_tuple());
         receive(place->second, value);
      }

      // The parts of a callback that came without a message.
      template <class H>
      H handleAt(mrti_bytes octets)
      {
         return makeHandle<H>(Octets(octets));
      }

      template <class Map>
      Map valuesOf(mrti_message const& message)
      {
         Map values;
         for (std::size_t i = 0; i < message.count; ++i) {
            receive(values, Octets(message.values[i].handle), Octets(message.values[i].value));
         }
         return values;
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
            Octets handle;
            Octets value;
            while (int const part = pair.next()) {
               if (part == 1) {
                  handle = readData(pair.message());
               } else if (part == 2) {
                  value = pair.octets();
               } else {
                  pair.skip();
               }
            }
            receive(values, handle, value);
         }
         return values;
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
