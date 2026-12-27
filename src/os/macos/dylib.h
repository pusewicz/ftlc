// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "support/containers.h"

namespace Ftl {

inline constexpr long native_function_base = 0x5F0000000000;

struct NativeSymbol {
    u32 library = 0;
    bool weak = false, tls = false;
};
struct NativeLibrary {
    String install_name;
    u32 current_version = 0x10000, compatibility_version = 0x10000;
    bool weak = false;
};

#if defined(FTL_OS_MACOS)
bool native_linking();
const NativeSymbol* native_symbol(StringView name);
#else
constexpr bool native_linking() { return false; }
constexpr const NativeSymbol* native_symbol(StringView) { return nullptr; }
#endif
const Vec<NativeLibrary>& native_libraries();
const Vec<String>& native_rpaths();

}
