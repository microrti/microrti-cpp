// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "encoding/datatype.h"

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
      }

      Constructed* constructedOf(DataElement const& element)
      {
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

      Description describe(DataElement const& element)
      {
         Constructed const* const constructed = constructedOf(element);
         return constructed == nullptr ? COMPLETE : constructed->description();
      }

      void dropValue(DataElement& copy)
      {
         if (Constructed* const constructed = constructedOf(copy)) {
            constructed->dropValues();
         } else if (is<HLAASCIIstring>(copy) || is<HLAunicodeString>(copy) || is<HLAopaqueData>(copy)
                    || is<HLAlogicalTime>(copy) || is<HLAlogicalTimeInterval>(copy)) {
            // Their encoding begins with a count: this one is empty. The others have a fixed size.
            copy.decodeFrom(Octets(COUNT_SIZE), 0);
         }
      }

      void refuseUnknownLayout(std::wstring const& what)
      {
         refuse(L"the octet boundary of " + what + L" is not known: an HLAvariantRecord there has no variants, "
                L"as in the prototype T() of an array template; give it an element that has every variant of its "
                L"datatype, or make the array from one, with HLAvariableArray(prototype) or HLAfixedArray(prototype, "
                L"length)");
      }
   }
}
