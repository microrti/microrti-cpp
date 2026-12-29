// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/codec.h"

#include <cstddef>
#include <cstdint>
#include <utility>

#include "core/conveyed_region.h"
#include "core/enums.h"

namespace microrti
{
   namespace internal
   {
      using namespace rti1516_2025;

      // ---- Writing ----

      void writeData(Writer& writer, int field, Octets octets)
      {
         std::size_t const data = writer.begin(field);
         writer.octets(1, octets);
         writer.end(data);
      }

      void receive(VariableLengthData& data, Octets value)
      {
         auto const address = reinterpret_cast<std::uintptr_t>(value.data);
         if (value.size >= LENT_FROM && address % alignof(std::max_align_t) == 0) {
            // The federate cannot write to it: it gets a reference to a const object. A copy has octets of its own.
            data.setDataPointer(const_cast<unsigned char*>(value.data), value.size);
         } else {
            data.setData(value.data, value.size);
         }
      }

      void writeRegionPairs(Writer& writer, int field, AttributeHandleSetRegionHandleSetPairVector const& pairs)
      {
         std::size_t const list = writer.begin(field);
         for (auto const& pair : pairs) {
            std::size_t const mark = writer.begin(1);
            writeHandleSet(writer, 1, pair.first);
            writeHandleSet(writer, 2, pair.second);
            writer.end(mark);
         }
         writer.end(list);
      }

      void writeTexts(Writer& writer, int field, std::set<std::wstring> const& texts)
      {
         for (auto const& text : texts) {
            writer.presentText(field, text);
         }
      }

      bool fitsTheProtocol(RangeBounds const& bounds)
      {
         // Through 64 bits: where `unsigned long` has 32, every bound fits.
         std::uint64_t const greatest = 0xFFFFFFFF;
         return std::uint64_t{bounds.getLowerBound()} <= greatest &&
                std::uint64_t{bounds.getUpperBound()} <= greatest;
      }

      void writeRangeBounds(Writer& writer, int field, RangeBounds const& bounds)
      {
         bool const fits = fitsTheProtocol(bounds);
         std::size_t const message = writer.begin(field);
         writer.uint32(1, fits ? static_cast<std::uint32_t>(bounds.getLowerBound()) : 0xFFFFFFFF);
         writer.uint32(2, fits ? static_cast<std::uint32_t>(bounds.getUpperBound()) : 0);
         writer.end(message);
      }

      std::wstring describe(RangeBounds const& bounds)
      {
         return L"[" + std::to_wstring(bounds.getLowerBound()) + L", " + std::to_wstring(bounds.getUpperBound()) +
                L")";
      }

      // ---- Reading ----

      Octets readData(Reader message)
      {
         Octets data;
         while (int const field = message.next()) {
            if (field == 1) {
               data = message.octets();
            } else {
               message.skip();
            }
         }
         return data;
      }

      RangeBounds readRangeBounds(Reader message)
      {
         RangeBounds bounds;
         while (int const field = message.next()) {
            if (field == 1) {
               bounds.setLowerBound(message.uint32());
            } else if (field == 2) {
               bounds.setUpperBound(message.uint32());
            } else {
               message.skip();
            }
         }
         return bounds;
      }

      namespace
      {
         // The messages of the repeated field 1 of a message.
         template <class Each>
         void eachMessage(Reader list, Each const& each)
         {
            while (int const field = list.next()) {
               if (field == 1) {
                  each(list.message());
               } else {
                  list.skip();
               }
            }
         }

         // A message of two texts.
         std::pair<std::wstring, std::wstring> readTwoTexts(Reader message)
         {
            std::pair<std::wstring, std::wstring> texts;
            while (int const field = message.next()) {
               if (field == 1) {
                  texts.first = message.text();
               } else if (field == 2) {
                  texts.second = message.text();
               } else {
                  message.skip();
               }
            }
            return texts;
         }
      }

      RegionHandleSet readConveyedRegions(Reader message)
      {
         RegionHandleSet regions;
         eachMessage(message, [&](Reader region) {
            ConveyedRanges ranges;
            eachMessage(region, [&](Reader range) {
               DimensionHandle dimension;
               RangeBounds bounds;
               while (int const field = range.next()) {
                  if (field == 1) {
                     dimension = readHandle<DimensionHandle>(range.message());
                  } else if (field == 2) {
                     bounds = readRangeBounds(range.message());
                  } else {
                     range.skip();
                  }
               }
               ranges[dimension] = bounds;
            });
            regions.insert(makeConveyedRegion(ranges));
         });
         return regions;
      }

      FederationExecutionInformationVector readFederationExecutions(Reader message)
      {
         FederationExecutionInformationVector executions;
         eachMessage(message, [&](Reader execution) {
            std::pair<std::wstring, std::wstring> const texts = readTwoTexts(execution);
            executions.emplace_back(texts.first, texts.second);
         });
         return executions;
      }

      FederationExecutionMemberInformationVector readFederationExecutionMembers(Reader message)
      {
         FederationExecutionMemberInformationVector members;
         eachMessage(message, [&](Reader member) {
            std::pair<std::wstring, std::wstring> const texts = readTwoTexts(member);
            members.emplace_back(texts.first, texts.second);
         });
         return members;
      }

      FederateHandleSaveStatusPairVector readSaveStatuses(Reader message)
      {
         FederateHandleSaveStatusPairVector statuses;
         eachMessage(message, [&](Reader pair) {
            FederateHandle federate;
            SaveStatus status = saveStatus(0);
            while (int const field = pair.next()) {
               if (field == 1) {
                  federate = readHandle<FederateHandle>(pair.message());
               } else if (field == 2) {
                  status = saveStatus(pair.number());
               } else {
                  pair.skip();
               }
            }
            statuses.emplace_back(federate, status);
         });
         return statuses;
      }

      FederateRestoreStatusVector readRestoreStatuses(Reader message)
      {
         FederateRestoreStatusVector statuses;
         eachMessage(message, [&](Reader entry) {
            FederateHandle before;
            FederateHandle after;
            RestoreStatus status = restoreStatus(0);
            while (int const field = entry.next()) {
               if (field == 1) {
                  before = readHandle<FederateHandle>(entry.message());
               } else if (field == 2) {
                  after = readHandle<FederateHandle>(entry.message());
               } else if (field == 3) {
                  status = restoreStatus(entry.number());
               } else {
                  entry.skip();
               }
            }
            statuses.emplace_back(before, after, status);
         });
         return statuses;
      }

      ConfigurationResult readConfigurationResult(Reader message)
      {
         ConfigurationResult result;
         while (int const field = message.next()) {
            switch (field) {
               case 1:
                  result.configurationUsed = message.boolean();
                  break;
               case 2:
                  result.addressUsed = message.boolean();
                  break;
               case 3:
                  result.additionalSettingsResult = additionalSettingsResultCode(message.number());
                  break;
               case 4:
                  result.message = message.text();
                  break;
               default:
                  message.skip();
            }
         }
         return result;
      }

      // ---- Results ----

      namespace
      {
         // The last field 1 of a response, read by `read`; `otherwise` without one.
         template <class T, class Read>
         T result(Reader response, T otherwise, Read const& read)
         {
            while (int const field = response.next()) {
               if (field == 1) {
                  otherwise = read(response);
               } else {
                  response.skip();
               }
            }
            return otherwise;
         }
      }

      bool resultBoolean(Reader response)
      {
         return result(response, false, [](Reader& r) { return r.boolean(); });
      }

      std::uint32_t resultUint32(Reader response)
      {
         return result(response, std::uint32_t{0}, [](Reader& r) { return r.uint32(); });
      }

      double resultFloat64(Reader response)
      {
         return result(response, 0.0, [](Reader& r) { return r.float64(); });
      }

      int resultNumber(Reader response)
      {
         return result(response, 0, [](Reader& r) { return r.number(); });
      }

      std::wstring resultText(Reader response)
      {
         return result(response, std::wstring(), [](Reader& r) { return r.text(); });
      }

      Reader resultMessage(Reader response)
      {
         bool found = false;
         Reader const message = result(response, Reader(), [&](Reader& r) {
            found = true;
            return r.message();
         });
         if (!found) {
            throw WireError("the response of the RTI lacks its result");
         }
         return message;
      }

      MessageRetractionHandle readMessageRetraction(Reader message)
      {
         bool valid = false;
         MessageRetractionHandle handle;
         while (int const field = message.next()) {
            if (field == 1) {
               valid = message.boolean();
            } else if (field == 2) {
               handle = readHandle<MessageRetractionHandle>(message.message());
            } else {
               message.skip();
            }
         }
         if (valid && !handle.isValid()) {
            throw WireError("a valid message retraction return lacks its handle");
         }
         return valid ? handle : MessageRetractionHandle();
      }

      bool readTimeQuery(Reader message, Octets& time)
      {
         bool valid = false;
         bool given = false;
         while (int const field = message.next()) {
            if (field == 1) {
               valid = message.boolean();
            } else if (field == 2) {
               time = readData(message.message());
               given = true;
            } else {
               message.skip();
            }
         }
         if (valid && !given) {
            throw WireError("a valid time query return lacks its logical time");
         }
         return valid;
      }
   }
}
