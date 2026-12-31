// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The plug-in of plug_in.cpp, when that one is compiled into a static library: this takes it out of there.

extern "C" bool plug_in();

bool (*theFederate)() = plug_in;
