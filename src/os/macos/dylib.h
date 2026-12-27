// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "support/containers.h"

namespace Ftl {

enum NativeSlot : u32 {
    native_ints = 0,
    native_floats = 64,
    native_result = 128,
    native_stack = 136,
    native_varargs = 144,
    native_vararg_count = 152,
    native_stack_args = 160
};

struct NativeSymbol {
    u32 library = 0;
    bool weak = false, tls = false;
};
struct NativeLibrary {
    String install_name;
    u32 current_version = 0x10000, compatibility_version = 0x10000;
    bool weak = false;
};

enum class NativeKind : u8 { File, Library, Framework };
struct NativeSearch {
    Vec<String> lib_dirs, framework_dirs;
    String sysroot;
};

bool native_add(NativeKind kind, const String& name, bool weak, const NativeSearch& search);
void native_add_rpath(const String& path);
void native_set_output(NativeLibrary library);
void native_place_functions(u64 content);
u64 native_content();
#if defined(FTL_OS_MACOS)
bool native_linking();
const NativeLibrary* native_output();
long native_function_base();
const NativeSymbol* native_symbol(StringView name);
#else
constexpr bool native_linking() { return false; }
constexpr const NativeLibrary* native_output() { return nullptr; }
constexpr long native_function_base() { return 0; }
constexpr const NativeSymbol* native_symbol(StringView) { return nullptr; }
#endif
const Vec<NativeLibrary>& native_libraries();
const Vec<String>& native_rpaths();

}
