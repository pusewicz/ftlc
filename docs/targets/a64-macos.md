# macOS (Apple silicon)

Experimental: macOS 11 or later on Apple silicon (no Intel Macs, no iOS).

- Output: a signed Mach-O executable.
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
- Install: `curl -fsSL https://ftlc.sh | bash`; `ftlc upgrade` works too. `ftlc` is not notarized: if you downloaded
  it with a browser, `xattr -d com.apple.quarantine ftlc` (curl sets no quarantine attribute).
- `-g` writes the symbol table and the types, but no function or line information yet.
