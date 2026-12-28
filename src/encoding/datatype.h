// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the constructed elements say of their datatype (layout.h), and learn from others of the same datatype.
#pragma once

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAfixedArray.h>
#include <RTI/encoding/HLAfixedRecord.h>
#include <RTI/encoding/HLAvariableArray.h>
#include <RTI/encoding/HLAvariantRecord.h>

#include "encoding/layout.h"
#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      // What the implementations of the constructed elements have in common.
      class Constructed
      {
      public:
         virtual ~Constructed() = default;

         // All the element says of its datatype.
         virtual LayoutPtr layout() const = 0;

         // Takes the variants that another element has and this one does not, and their declarations, without the
         // values. What contradicts this one is left aside. The element can then hold any value the other can.
         virtual void learn(Constructed const& other) = 0;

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

      // What an element says of its datatype, and its implementation if it is of these classes or derived from them.
      // Any other is taken at its word, getOctetBoundary, and so is a class of the federate derived from these that
      // has an octet boundary of its own: its parts do not tell how it is encoded.
      struct Described
      {
         Constructed* constructed;
         LayoutPtr layout;
      };

      Described describe(DataElement const& element);

      // Forgets the value of any element that is a copy: it is made the prototype of an array, which takes a copy for
      // each element a count claims, and that must not depend on how large the element of the federate was.
      void dropValue(DataElement& copy);
   }
}
