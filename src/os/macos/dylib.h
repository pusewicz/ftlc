// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "support/containers.h"

namespace Ftl {

struct NativeSymbol {
    u32 library = 0;
    bool weak = false, tls = false;
};
struct NativeLibrary {
    String install_name;
    u32 current_version = 0x10000, compatibility_version = 0x10000;
    bool weak = false;
};

bool native_linking();
const NativeSymbol* native_symbol(StringView name);
const Vec<NativeLibrary>& native_libraries();
const Vec<String>& native_rpaths();

}
