// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// How much an element says of its datatype.
//
// Where a value is put depends on the octet boundary of its datatype, and that of an HLAvariantRecord on all of
// its alternatives (IEEE 1516.2-2025, 4.14.10.2). Without any it still answers getOctetBoundary, with a number
// that means nothing. The templates of the headers make such records: HLAvariableArrayT<T> has the prototype T(),
// and the isSameTypeAs of HLAvariantRecordT compares the class alone, so the array takes elements its prototype
// does not describe. Placing them by that number would give wrong octets without a word: the containers ask
// here first, and refuse what they cannot place.
#pragma once

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAfixedArray.h>
#include <RTI/encoding/HLAfixedRecord.h>
#include <RTI/encoding/HLAvariableArray.h>
#include <RTI/encoding/HLAvariantRecord.h>

#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      // From the least to the most. A constructed element says as much as the part that says the least.
      enum Description
      {
         // An HLAvariantRecord without variants: nobody can tell the octet boundary. One that only has
         // discriminants declared without a variant is the same: they do not say there are no others.
         LAYOUT_UNKNOWN,
         // An HLAextendableVariantRecord without variants: its octet boundary is always 8, and it writes the
         // length of what it does not know. Values can be passed on, and not read.
         VARIANTS_UNKNOWN,
         COMPLETE
      };

      // What the implementations of the constructed elements have in common.
      class Constructed
      {
      public:
         virtual ~Constructed() = default;
         virtual Description description() const = 0;

         // Forgets the values that take memory and keeps the datatype. Only for an element whose parts are all
         // its own. It can still be encoded.
         virtual void dropValues() = 0;
      };

      // Each is defined with the implementation of its class.
      Constructed* implementationOf(rti1516_2025::HLAextendableVariantRecord const& element);
      Constructed* implementationOf(rti1516_2025::HLAfixedArray const& element);
      Constructed* implementationOf(rti1516_2025::HLAfixedRecord const& element);
      Constructed* implementationOf(rti1516_2025::HLAvariableArray const& element);
      Constructed* implementationOf(rti1516_2025::HLAvariantRecord const& element);

      // The headers keep the implementation protected, so it is reached as a derived class does.
      template <class Element> struct Access : public Element
      {
         static auto implementation(Element const& element)
         {
            return element.*(&Access::_impl);
         }
      };

      // The implementation of an element of these classes or derived from them, null for any other.
      Constructed* constructedOf(DataElement const& element);

      // An element of any other class says all there is: an element of the federate is taken at its word.
      Description describe(DataElement const& element);

      // The same for any element that is a copy: it is made the prototype of an array, which takes a copy for each
      // element a count claims, and that must not depend on how large the element of the federate was.
      void dropValue(DataElement& copy);

      // Refuses `what`, whose layout is not known, and says what to do.
      [[noreturn]] void refuseUnknownLayout(std::wstring const& what);
   }
}
