// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "encoding/layout.h"

#include <algorithm>
#include <utility>

#include "encoding/datatype.h"

namespace microrti
{
   namespace internal
   {
      namespace
      {
         thread_local Handed const* handed = nullptr;

         wchar_t const* const WAY_OUT = L"make the array from an element that has every variant of the datatype, "
            L"with HLAvariableArray(prototype) or HLAfixedArray(prototype, length)";
      }

      Layout::Layout(Kind kind, unsigned int own, Parts parts, Alternatives alternatives, std::size_t index)
         : _kind(kind),
           _own(own),
           _parts(std::move(parts)),
           _alternatives(std::move(alternatives)),
           _index(index),
           _alternativeBoundary(1),
           _boundary(own),
           _contradicts(kind == CONTRADICTION),
           _problem(nullptr)
      {
         for (LayoutPtr const& part : _parts) {
            _boundary = std::max(_boundary, part->_boundary);
            _contradicts = _contradicts || part->_contradicts;
            _problem = _problem == nullptr ? part->_problem : _problem;
         }
         bool any = false;
         for (Alternatives::value_type const& alternative : _alternatives) {
            if (alternative.second != nullptr) {
               any = true;
               _alternativeBoundary = std::max(_alternativeBoundary, alternative.second->_boundary);
               _contradicts = _contradicts || alternative.second->_contradicts;
               _problem = _problem == nullptr ? alternative.second->_problem : _problem;
            }
         }
         if (kind == EXTENDABLE) {
            // Is placed the same whatever its alternatives are (4.14.10.3).
            _problem = nullptr;
         } else {
            _boundary = std::max(_boundary, _alternativeBoundary);
            // Discriminants that were only declared do not say that there are no others.
            if (kind == CONTRADICTION || (kind == VARIANTS && !any)) {
               _problem = this;
            }
         }
      }

      LayoutPtr Layout::value(unsigned int boundary)
      {
         // Never deleted, elements may be encoded until the process ends; so the pointers own nothing, and to copy
         // one counts nothing.
         static LayoutPtr const* const usual = [] {
            LayoutPtr* const made = new LayoutPtr[9];
            for (unsigned int i = 1; i < 9; ++i) {
               made[i] = LayoutPtr(LayoutPtr(), new Layout(VALUE, i, Parts(), Alternatives()));
            }
            return made;
         }();
         unsigned int const least = std::max(1u, boundary);
         return least < 9 ? usual[least] : LayoutPtr(new Layout(VALUE, least, Parts(), Alternatives()));
      }

      LayoutPtr Layout::parts(unsigned int own, Parts parts)
      {
         unsigned int boundary = own;
         for (LayoutPtr const& part : parts) {
            if (part->_kind != VALUE) {
               return LayoutPtr(new Layout(PARTS, own, std::move(parts), Alternatives()));
            }
            boundary = std::max(boundary, part->_boundary);
         }
         return value(boundary);
      }

      LayoutPtr Layout::variants(unsigned int discriminant, Alternatives alternatives)
      {
         return LayoutPtr(new Layout(VARIANTS, std::max(1u, discriminant), Parts(), std::move(alternatives)));
      }

      LayoutPtr Layout::extendable(unsigned int boundary, Alternatives alternatives)
      {
         return LayoutPtr(new Layout(EXTENDABLE, boundary, Parts(), std::move(alternatives)));
      }

      LayoutPtr Layout::contradiction(std::size_t index, unsigned int boundary)
      {
         return LayoutPtr(new Layout(CONTRADICTION, boundary, Parts(), Alternatives(), index));
      }

      LayoutPtr Layout::part(std::size_t index) const
      {
         return index < _parts.size() ? _parts[index] : LayoutPtr();
      }

      LayoutPtr Layout::alternative(Octets const& discriminant) const
      {
         Alternatives::const_iterator const found = _alternatives.find(discriminant);
         return found == _alternatives.end() ? LayoutPtr() : found->second;
      }

      void Layout::refusePlace(std::wstring const& what) const
      {
         if (_problem->_kind == CONTRADICTION) {
            refuse(L"the element at index " + std::to_wstring(_problem->_index) + L" of an array is of another "
                   L"datatype than the prototype or the elements before it: they give a variant, or another part, "
                   L"different octet boundaries; " + WAY_OUT);
         }
         refuse(L"the octet boundary of " + what + L" is not known: an HLAvariantRecord there has no variants, as in "
                L"the prototype T() of an array template; give it an element that has every variant of its datatype, "
                L"or " + WAY_OUT);
      }

      bool Layout::resembles(Layout const& other) const
      {
         return _kind == other._kind && _own == other._own && _parts.size() == other._parts.size();
      }

      bool Layout::holds(Layout const& other) const
      {
         if (this == &other) {
            return true;
         }
         if (_kind == CONTRADICTION || !resembles(other)) {
            return false;
         }
         for (std::size_t i = 0; i < _parts.size(); ++i) {
            if (!_parts[i]->holds(*other._parts[i])) {
               return false;
            }
         }
         for (Alternatives::value_type const& theirs : other._alternatives) {
            Alternatives::const_iterator const ours = _alternatives.find(theirs.first);
            if (ours == _alternatives.end()
                || (theirs.second != nullptr && (ours->second == nullptr || !ours->second->holds(*theirs.second)))) {
               return false;
            }
         }
         return true;
      }

      LayoutPtr united(LayoutPtr const& left, LayoutPtr const& right)
      {
         if (left->_kind == Layout::CONTRADICTION || left->holds(*right)) {
            return left;
         }
         if (right->_kind == Layout::CONTRADICTION) {
            return right;
         }
         if (left->_kind == Layout::VALUE || right->_kind == Layout::VALUE) {
            return left->_boundary != right->_boundary ? LayoutPtr() : left->_kind == Layout::VALUE ? right : left;
         }
         if (!left->resembles(*right)) {
            return LayoutPtr();
         }
         Layout::Parts parts = left->_parts;
         for (std::size_t i = 0; i < parts.size(); ++i) {
            LayoutPtr both = united(parts[i], right->_parts[i]);
            if (both == nullptr) {
               return both;
            }
            parts[i] = std::move(both);
         }
         Layout::Alternatives alternatives = left->_alternatives;
         for (Layout::Alternatives::value_type const& theirs : right->_alternatives) {
            LayoutPtr& ours = alternatives[theirs.first];
            // The one that has the alternative knows; an element that holds the discriminant without it is refused.
            if (ours == nullptr) {
               ours = theirs.second;
            } else if (theirs.second != nullptr) {
               LayoutPtr both = united(ours, theirs.second);
               if (both == nullptr) {
                  return both;
               }
               ours = std::move(both);
            }
         }
         return LayoutPtr(new Layout(left->_kind, left->_own, std::move(parts), std::move(alternatives)));
      }

      Handed::Handed(Constructed const* part, LayoutPtr const& layout)
         : _part(part), _layout(layout), _outer(part == nullptr ? nullptr : handed)
      {
         if (part != nullptr) {
            handed = this;
         }
      }

      Handed::~Handed()
      {
         if (_part != nullptr) {
            handed = _outer;
         }
      }

      LayoutPtr Handed::to(Constructed const& element)
      {
         return handed != nullptr && handed->_part == &element ? handed->_layout : element.layout();
      }
   }
}
