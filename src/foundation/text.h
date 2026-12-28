// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Between the wide strings of the API and UTF-8. A wchar_t is a UTF-16 unit where it has 16 bits (Windows)
// and a Unicode scalar value where it has 32.
#pragma once

#include <string>

namespace microrti
{
   namespace internal
   {
      // Whatever is not Unicode (a lone surrogate, a number above U+10FFFF) becomes U+FFFD.
      std::string toUtf8(std::wstring const& text);

      // Malformed UTF-8 becomes U+FFFD, one per maximal ill-formed part.
      std::wstring fromUtf8(char const* data, std::size_t length);
      std::wstring fromUtf8(std::string const& text);
   }
}
