// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The discriminant of a variant record and the alternatives it selects, shared by the two variant records.
//
// Discriminants are compared by their octets. The header offers DataElement::hash for that, but two
// discriminants may have one hash.
//
// The interface has no way to say that an enumerator has no alternative: a null pointer is refused, and an
// element without octets is an alternative all the same. So a discriminant that is selected and has nothing
// added for it is that enumerator (4.14.10.2: the record is then the discriminant alone), when encoding and
// when decoding, and only getVariant fails. A record whose discriminant was never selected cannot be encoded.
#pragma once

#include <map>
#include <memory>

#include "encoding/slot.h"
#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      class Variants
      {
      public:
         explicit Variants(DataElement const& prototype);
         Variants(Variants const& rhs);
         Variants& operator=(Variants const&) = delete;

         // The selected discriminant, or the prototype. One element for the life of the record: selecting and
         // decoding write into it, so a reference to it stays good.
         DataElement const& discriminant() const
         {
            return *_discriminant;
         }

         bool hasDiscriminantType(DataElement const& discriminant) const
         {
            return _discriminant->isSameTypeAs(discriminant);
         }

         // Each selects the discriminant it is given, as the header says of all of them.
         void add(DataElement const& discriminant, DataElement const& value);
         void addPointer(DataElement const& discriminant, DataElement* lent);
         void set(DataElement const& discriminant, DataElement const& value);
         void setPointer(DataElement const& discriminant, DataElement* lent);
         void select(DataElement const& discriminant);

         // The alternative of the selected discriminant, null if it has none; refuses if none is selected.
         DataElement* selected() const;

         // The same for getVariant: refuses if there is no alternative.
         DataElement const& variant() const;

         // True if `discriminant` has an alternative of the datatype of `value`.
         bool hasVariantType(DataElement const& discriminant, DataElement const& value) const;

         // The largest octet boundary of all the alternatives, 1 without any.
         unsigned int boundary() const;

         // Decodes the discriminant and selects it. Returns the index after it.
         std::size_t readDiscriminant(Octets const& buffer, std::size_t index);

         // True if both have the same discriminant datatype, the same discriminants, and the same datatype
         // for each: the layout of a variant record depends on all of its alternatives.
         bool sameTypes(Variants const& other) const;

      private:
         typedef std::map<Octets, Slot> Alternatives;

         Octets keyOf(DataElement const& discriminant) const;
         void insert(DataElement const& discriminant, Slot alternative);
         void replace(DataElement const& discriminant, DataElement const& value, DataElement* lent);
         void selectKey(Octets const& key);
         DataElement* find(Octets const& key) const;

         std::unique_ptr<DataElement> const _discriminant;
         Alternatives _alternatives;
         bool _selected;
      };
   }
}
