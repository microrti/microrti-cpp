// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The discriminant of a variant record and the alternatives it selects, shared by the two variant records.
//
// Discriminants are compared by their octets. The header offers DataElement::hash for that, but two
// discriminants may have one hash.
//
// An enumerator without alternative (4.14.10.2: the record is then the discriminant alone) has no method of
// its own in the interface: a null pointer is refused, and an element without octets is an alternative all the
// same. It is declared by setDiscriminant, given a discriminant nothing was added for. The record then knows
// it, as a discriminant with a variant: it can be encoded and decoded, and only getVariant fails.
//
// The declaration matters when decoding. An HLAvariantRecord does not say how long it is: taking a
// discriminant nobody declared would read the alternative of a sender that has one as the fields that follow.
//
// A record whose discriminant was never selected cannot be encoded.
#pragma once

#include <map>
#include <memory>
#include <set>

#include "encoding/datatype.h"
#include "encoding/slot.h"
#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      class Variants
      {
      public:
         // Makes the layout of the record from its discriminant and what its alternatives say.
         typedef LayoutPtr (*Maker)(DataElement const& discriminant, Layout::Alternatives alternatives);

         Variants(DataElement const& prototype, Maker maker);
         Variants(Variants const& rhs);
         Variants& operator=(Variants const&) = delete;

         // The selected discriminant, or the prototype. One element for the life of the record: selecting
         // writes into it, so a reference to it stays good.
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

         // Selects a discriminant, and declares it if it has no alternative.
         void select(DataElement const& discriminant);

         // The octets of the selected discriminant; refuses if none is selected.
         Octets selected() const;

         // The alternative of the selected discriminant, for getVariant: refuses if it has none.
         DataElement const& variant() const;

         // True if `discriminant` has an alternative of the datatype of `value`.
         bool hasVariantType(DataElement const& discriminant, DataElement const& value) const;

         // The largest octet boundary of all the alternatives, 1 without any.
         unsigned int boundary() const;

         // What the record says: every alternative of its datatype, and the discriminants declared without one.
         LayoutPtr layout() const
         {
            return _layout != nullptr ? _layout : made();
         }

         // Takes the alternatives and the declarations of another record, without the values.
         void learn(Variants const& other);

         // Keeps the alternatives, the declarations and the discriminant, without the values.
         void dropValues();

         // Decodes a discriminant and gives its octets, which the next methods take. Nothing is
         // selected yet: a value that is refused leaves the record its discriminant. Returns the index after it.
         std::size_t readDiscriminant(Octets const& buffer, std::size_t index, Octets& key) const;

         // The alternative of a discriminant, null if it has none.
         Slot const* find(Octets const& key) const;

         // How to place the alternative of a discriminant, by the layout of the record.
         LayoutPtr placed(Octets const& key, Layout const& layout) const;

         // True if a discriminant has an alternative or was declared without one.
         bool knows(Octets const& key) const;

         void selectKey(Octets const& key);

         // True if both have the same discriminant datatype, the same discriminants with an alternative, and
         // the same datatype for each: the layout of a variant record depends on all of its alternatives. A
         // declared discriminant changes no layout, and selecting one does not make another datatype.
         bool sameTypes(Variants const& other) const;

      private:
         typedef std::map<Octets, Slot> Alternatives;

         Octets keyOf(DataElement const& discriminant) const;
         void insert(DataElement const& discriminant, Slot alternative);
         void replace(DataElement const& discriminant, DataElement const& value, DataElement* lent);
         LayoutPtr made() const;

         // Makes the layout again after a change of the alternatives or the declarations.
         void settle();

         Maker const _maker;
         std::unique_ptr<DataElement> const _discriminant;
         Alternatives _alternatives;
         // The discriminants select was given. One that has an alternative, now or later, is known by it.
         std::set<Octets> _declared;
         bool _selected;
         // Kept while every alternative is a copy, null otherwise: the caller may give its own element variants at
         // any time. Made when the record changes and not when it is read, which several threads may do at once.
         LayoutPtr _layout;
      };
   }
}
