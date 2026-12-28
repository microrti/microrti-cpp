// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What is said of a datatype, as far as it decides where the parts of a value are placed (IEEE 1516.2-2025,
// 4.14.10).
//
// The octet boundary of an HLAvariantRecord is the largest of all its alternatives (4.14.10.2), and an element only
// knows those it was given. A record made for one value may have a single one, the prototype T() of an array template
// has none, and the isSameTypeAs of HLAvariantRecordT compares the class alone: an array takes them all. Its
// elements are of one datatype, so the array puts together what each of them says (`united`), at any depth, and
// places every element by the result.
//
// The outermost value makes its layout once, before it is encoded or decoded, and hands each part its own (`Handed`).
// Where nobody said enough a layout has a problem: the place is not known, and what depends on it is refused rather
// than given octets that are not those of its datatype.
#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      class Constructed;
      class Layout;
      typedef std::shared_ptr<Layout const> LayoutPtr;

      class Layout
      {
      public:
         // The fields of a record in order, or the one element of an array.
         typedef std::vector<LayoutPtr> Parts;
         // By the octets of the discriminant; null for one that was declared without alternative.
         typedef std::map<Octets, LayoutPtr> Alternatives;

         // An element without variant records in it: its octet boundary is all there is to say.
         static LayoutPtr value(unsigned int boundary);

         // Is a value if all the parts are. `own` is the octet boundary without them.
         static LayoutPtr parts(unsigned int own, Parts parts);
         static LayoutPtr variants(unsigned int discriminant, Alternatives alternatives);
         static LayoutPtr extendable(unsigned int boundary, Alternatives alternatives);

         // Of the elements of an array when the one at `index` is not of the datatype of the others.
         static LayoutPtr contradiction(std::size_t index);

         unsigned int boundary() const
         {
            return _boundary;
         }

         // True if the octet boundary is all there is to say.
         bool isValue() const
         {
            return _kind == VALUE;
         }

         // The largest octet boundary of the alternatives.
         unsigned int alternativeBoundary() const
         {
            return _alternativeBoundary;
         }

         // Null if this does not say it.
         LayoutPtr part(std::size_t index) const
         {
            return index < _parts.size() ? _parts[index] : LayoutPtr();
         }

         LayoutPtr alternative(Octets const& discriminant) const;

         // True if the place of an element is known, and that of its parts.
         bool known() const
         {
            return _problem == nullptr;
         }

         // True if this is of elements that are not of one datatype.
         bool isContradiction() const
         {
            return _kind == CONTRADICTION;
         }

         // The same for this or any part of it.
         bool contradicts() const
         {
            return _contradicts;
         }

         // Refuses `what`, whose place is not known, and says what to do.
         [[noreturn]] void refusePlace(std::wstring const& what) const;

      private:
         enum Kind
         {
            VALUE,
            PARTS,
            VARIANTS,
            EXTENDABLE,
            CONTRADICTION
         };

         Layout(Kind kind, unsigned int own, Parts parts, Alternatives alternatives, std::size_t index = 0);

         // True if `other` is the same but for what the parts say.
         bool resembles(Layout const& other) const;

         // True if `other`, of the same datatype, says nothing that this does not.
         bool holds(Layout const& other) const;

         friend LayoutPtr united(LayoutPtr const& left, LayoutPtr const& right);

         Kind const _kind;
         unsigned int const _own;
         Parts const _parts;
         Alternatives const _alternatives;
         // Of the element that contradicts the others.
         std::size_t const _index;
         unsigned int _alternativeBoundary;
         unsigned int _boundary;
         bool _contradicts;
         // This layout or the part of it that is not known, null if all is.
         Layout const* _problem;
      };

      // What two elements of one datatype say together: `left` itself if `right` adds nothing, null if they cannot be
      // of one datatype.
      LayoutPtr united(LayoutPtr const& left, LayoutPtr const& right);

      // The layout a constructed element gives one of its parts for the time of a call. It goes beside the call, by
      // thread, and not around it: the class of the part may be derived from one of the standard, by the federate,
      // and have its own encodeInto.
      class Handed
      {
      public:
         // Nothing is handed to a null part, one that is not a constructed element. `layout` must outlive this.
         Handed(Constructed const* part, LayoutPtr const& layout) : _part(part), _layout(layout), _outer(nullptr)
         {
            if (part != nullptr) {
               begin();
            }
         }

         ~Handed()
         {
            if (_part != nullptr) {
               end();
            }
         }

         Handed(Handed const&) = delete;
         Handed& operator=(Handed const&) = delete;

         // What the element that contains this one handed it, or what it says itself.
         static LayoutPtr to(Constructed const& element);

      private:
         void begin();
         void end();

         Constructed const* const _part;
         LayoutPtr const& _layout;
         Handed const* _outer;
      };
   }
}
