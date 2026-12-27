# macOS (Apple silicon)

Experimental: macOS 11 or later on Apple silicon (no Intel Macs, no iOS).

- Output: a signed Mach-O executable or dylib.
- Programs see FTLC's own C library; Linux-only calls (`epoll`, `inotify`, ...) are compile errors.
- Apple's framework headers (AppKit, Foundation, `<dispatch/dispatch.h>`) do not compile.
- `<objc/runtime.h>` and `<objc/message.h>` are FTLC's own: the runtime's C functions, no Objective-C syntax.
- `int64_t` is `long` (Apple: `long long`); `long double` is 8 bytes.
- No `-S`, no other compilers' objects or static libraries.
- Prebuilt dylibs and frameworks link: `ftlc main.c -L dir -lfoo path/libbar.dylib -framework CoreFoundation
  -rpath dir`. The system's libraries come from the SDK's `.tbd` stubs (`-isysroot`, `SDKROOT` or `xcrun`).
  `-weak-l<name>` and `-weak_framework` link weakly; `-lm`, `-lc`, `-lSystem`, `-lpthread`, `-ldl` need nothing.
- A dylib's variable is an ordinary `extern` one. A thread-local variable of a dylib is an error, and a variable
  renamed with an `asm` label is not looked up in the dylibs.
- Calls into a dylib follow Apple's calling convention: structs by value, variadic functions, and callbacks from any
  thread. `long double`, `_BitInt`, `__int128`, vectors, C++ classes that are not trivially copyable and, in variadic
  arguments, 16-byte-aligned structs are not supported there: a direct call is an error, a call through a function
  pointer ends the program (or, for variadic arguments, passes wrong values).
- A C++ exception that leaves a callback calls `std::terminate`. In C, a static initializer cannot use the address of
  a function from a weakly linked library.
- The program and its dylibs have separate C libraries. Do not share a `FILE*`, a `pthread_t`, a `jmp_buf`, `errno`,
  or memory from `malloc` (free it on the side that allocated it).
- The address of a dylib's function works for calls and callbacks, but differs from the one `dlsym` returns in the dylib.
- `-shared` (or `-dynamiclib`) makes a dylib, for `dlopen` or for linking: `-install_name`, `-current_version` and
  `-compatibility_version` work. It exports the functions with C linkage that are not `static`, and those with
  `export_name`; it exports no variables, no function with an unsupported type, and ignores `visibility`. Unloading runs its
  `atexit` functions and static destructors, but keeps its `malloc` memory. Load a dylib once: with two identical
  copies open, function pointers of the first copy call the second.
  When a thread that the dylib did not create ends, the dylib's `thread_local` and thread key destructors do not run,
  and the memory that its heap keeps for that thread is reused when the next such thread enters
  (one at a time, so a burst of threads can leave memory until the dylib is used again by as many).
  A signal handler in a dylib can crash if the signal arrives while such a thread ends: put handlers in the program.
- `dlopen` works in programs that link a dylib; in others it returns null.
- Install: `curl -fsSL https://ftlc.sh | bash`; `ftlc upgrade` works too. `ftlc` is not notarized: if you downloaded
  it with a browser, `xattr -d com.apple.quarantine ftlc` (curl sets no quarantine attribute).
- `-g` writes the symbol table and the types, but no function or line information yet.
