// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "encoding/datatype.h"

#include <typeinfo>
#include <utility>

#include <RTI/encoding/BasicDataElements.h>
#include <RTI/encoding/HLAlogicalTime.h>
#include <RTI/encoding/HLAlogicalTimeInterval.h>
#include <RTI/encoding/HLAopaqueData.h>

using namespace rti1516_2025;

namespace microrti
{
   namespace internal
   {
      namespace
      {
         template <class Element> bool is(DataElement const& element)
         {
            return dynamic_cast<Element const*>(&element) != nullptr;
         }

         // True if `type` is one of these classes itself, not one derived from it.
         template <class... Elements> bool isOneOf(std::type_info const& type)
         {
            bool found = false;
            int const each[] = {(found = found || type == typeid(Elements), 0)...};
            static_cast<void>(each);
            return found;
         }

         // Most elements are of these. To see it takes much less than the casts below, which all fail for them.
         bool isBasic(DataElement const& element)
         {
            return isOneOf<HLAfloat64BE, HLAinteger32BE, HLAfloat32BE, HLAinteger64BE, HLAinteger16BE, HLAoctet,
                           HLAbyte, HLAboolean, HLAunicodeString, HLAASCIIstring, HLAASCIIchar, HLAunicodeChar,
                           HLAoctetPairBE, HLAunsignedInteger16BE, HLAunsignedInteger32BE, HLAunsignedInteger64BE,
                           HLAfloat32LE, HLAfloat64LE, HLAinteger16LE, HLAinteger32LE, HLAinteger64LE,
                           HLAoctetPairLE, HLAunsignedInteger16LE, HLAunsignedInteger32LE,
                           HLAunsignedInteger64LE>(typeid(element));
         }

         Constructed* implementationIn(DataElement const& element)
         {
            if (isBasic(element)) {
               return nullptr;
            }
            if (auto const* const record = dynamic_cast<HLAfixedRecord const*>(&element)) {
               return implementationOf(*record);
            }
            if (auto const* const array = dynamic_cast<HLAvariableArray const*>(&element)) {
               return implementationOf(*array);
            }
            if (auto const* const array = dynamic_cast<HLAfixedArray const*>(&element)) {
               return implementationOf(*array);
            }
            if (auto const* const record = dynamic_cast<HLAvariantRecord const*>(&element)) {
               return implementationOf(*record);
            }
            if (auto const* const record = dynamic_cast<HLAextendableVariantRecord const*>(&element)) {
               return implementationOf(*record);
            }
            return nullptr;
         }
      }

      Described describe(DataElement const& element)
      {
         unsigned int const boundary = element.getOctetBoundary();
         if (Constructed* const constructed = implementationIn(element)) {
            LayoutPtr layout = constructed->layout();
            if (layout->boundary() == boundary) {
               return {constructed, std::move(layout)};
            }
         }
         return {nullptr, Layout::value(boundary)};
      }

      void dropValue(DataElement& copy)
      {
         if (Constructed* const constructed = implementationIn(copy)) {
            constructed->dropValues();
         } else if (is<HLAASCIIstring>(copy) || is<HLAunicodeString>(copy) || is<HLAopaqueData>(copy)
                    || is<HLAlogicalTime>(copy) || is<HLAlogicalTimeInterval>(copy)) {
            // Their encoding begins with a count: this one is empty. The others have a fixed size.
            copy.decodeFrom(Octets(COUNT_SIZE), 0);
         }
      }
   }
}
