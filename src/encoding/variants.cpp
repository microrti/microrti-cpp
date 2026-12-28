// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "encoding/variants.h"

#include <algorithm>
#include <utility>

namespace microrti
{
   namespace internal
   {
      Variants::Variants(DataElement const& prototype, Maker maker)
         : _maker(maker),
           _discriminant(copyOf(prototype)),
           _alternatives(),
           _declared(),
           _selected(false),
           _layout(made())
      {
      }

      Variants::Variants(Variants const& rhs)
         : _maker(rhs._maker),
           _discriminant(copyOf(*rhs._discriminant)),
           _alternatives(rhs._alternatives),
           _declared(rhs._declared),
           _selected(rhs._selected),
           _layout(rhs.layout())
      {
      }

      LayoutPtr Variants::made() const
      {
         Layout::Alternatives layouts;
         for (Alternatives::value_type const& alternative : _alternatives) {
            layouts.emplace(alternative.first, alternative.second.layout());
         }
         for (Octets const& key : _declared) {
            layouts.emplace(key, nullptr);
         }
         return _maker(*_discriminant, std::move(layouts));
      }

      void Variants::settle()
      {
         _layout.reset();
         for (Alternatives::value_type const& alternative : _alternatives) {
            if (!alternative.second.owned()) {
               return;
            }
         }
         _layout = made();
      }

      Octets Variants::keyOf(DataElement const& discriminant) const
      {
         if (!hasDiscriminantType(discriminant)) {
            refuse(L"the discriminant does not have the datatype of the discriminants of the record");
         }
         Octets key;
         discriminant.encodeInto(key);
         return key;
      }

      Slot const* Variants::find(Octets const& key) const
      {
         Alternatives::const_iterator const found = _alternatives.find(key);
         return found == _alternatives.end() ? nullptr : &found->second;
      }

      LayoutPtr Variants::placed(Octets const& key, Layout const& layout) const
      {
         LayoutPtr const said = layout.alternative(key);
         return said != nullptr ? said : find(key)->layout();
      }

      bool Variants::knows(Octets const& key) const
      {
         return find(key) != nullptr || _declared.count(key) != 0;
      }

      void Variants::selectKey(Octets const& key)
      {
         _discriminant->decodeFrom(key, 0);
         _selected = true;
      }

      void Variants::insert(DataElement const& discriminant, Slot alternative)
      {
         Octets const key = keyOf(discriminant);
         if (!_alternatives.insert(std::make_pair(key, std::move(alternative))).second) {
            refuse(L"the discriminant already has a variant");
         }
         settle();
         selectKey(key);
      }

      void Variants::add(DataElement const& discriminant, DataElement const& value)
      {
         insert(discriminant, Slot(value));
      }

      void Variants::addPointer(DataElement const& discriminant, DataElement* lent)
      {
         insert(discriminant, Slot(lent));
      }

      void Variants::replace(DataElement const& discriminant, DataElement const& value, DataElement* lent)
      {
         Octets const key = keyOf(discriminant);
         Alternatives::iterator const found = _alternatives.find(key);
         if (found == _alternatives.end()) {
            refuse(L"the discriminant has no variant");
         }
         if (!found->second.accepts(value)) {
            refuse(L"the value does not have the datatype of the variant of the discriminant");
         }
         LayoutPtr const before = found->second.layout();
         if (lent != nullptr) {
            found->second.refer(lent, before);
         } else {
            found->second.set(value);
         }
         if (!found->second.says(before)) {
            settle();
         }
         selectKey(key);
      }

      void Variants::set(DataElement const& discriminant, DataElement const& value)
      {
         replace(discriminant, value, nullptr);
      }

      void Variants::setPointer(DataElement const& discriminant, DataElement* lent)
      {
         if (lent == nullptr) {
            refuse(L"a null pointer to an element");
         }
         replace(discriminant, *lent, lent);
      }

      void Variants::select(DataElement const& discriminant)
      {
         Octets const key = keyOf(discriminant);
         if (_declared.insert(key).second && find(key) == nullptr) {
            settle();
         }
         selectKey(key);
      }

      Octets Variants::selected() const
      {
         if (!_selected) {
            refuse(L"no discriminant has been given to the variant record");
         }
         return keyOf(*_discriminant);
      }

      DataElement const& Variants::variant() const
      {
         Slot const* const alternative = find(selected());
         if (alternative == nullptr) {
            refuse(L"the discriminant has no variant");
         }
         return alternative->element();
      }

      bool Variants::hasVariantType(DataElement const& discriminant, DataElement const& value) const
      {
         if (!hasDiscriminantType(discriminant)) {
            return false;
         }
         Slot const* const alternative = find(keyOf(discriminant));
         return alternative != nullptr && alternative->element().isSameTypeAs(value);
      }

      unsigned int Variants::boundary() const
      {
         unsigned int boundary = 1;
         for (Alternatives::value_type const& alternative : _alternatives) {
            boundary = std::max(boundary, alternative.second.layout()->boundary());
         }
         return boundary;
      }

      void Variants::learn(Variants const& other)
      {
         _layout.reset();
         for (Alternatives::value_type const& alternative : other._alternatives) {
            Alternatives::iterator const found = _alternatives.find(alternative.first);
            if (found != _alternatives.end()) {
               found->second.learn(alternative.second);
            } else {
               Slot copy(alternative.second);
               dropValue(copy.element());
               _alternatives.insert(std::make_pair(alternative.first, std::move(copy)));
            }
         }
         _declared.insert(other._declared.begin(), other._declared.end());
         settle();
      }

      void Variants::dropValues()
      {
         for (Alternatives::value_type const& alternative : _alternatives) {
            dropValue(alternative.second.element());
         }
      }

      std::size_t Variants::readDiscriminant(Octets const& buffer, std::size_t index, Octets& key) const
      {
         std::unique_ptr<DataElement> const received = copyOf(*_discriminant);
         std::size_t const at = readPart(*received, buffer, index, index);
         key = keyOf(*received);
         return at;
      }

      bool Variants::sameTypes(Variants const& other) const
      {
         return hasDiscriminantType(*other._discriminant) && _alternatives.size() == other._alternatives.size()
            && std::equal(_alternatives.begin(), _alternatives.end(), other._alternatives.begin(),
                          [](Alternatives::value_type const& left, Alternatives::value_type const& right) {
                             return left.first == right.first
                                && left.second.element().isSameTypeAs(right.second.element());
                          });
      }
   }
}
