// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include "os/macos/dylib.h"
#include "support/common.h"

#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace Ftl {

namespace {

constexpr u32 mh_magic_64 = 0xfeedfacf, cpu_arm64 = 0x0100000c, mh_dylib = 6, mh_dylib_stub = 9;
constexpr int max_depth = 64;

struct Export {
    String name;
    bool tls = false;
};
struct Image {
    String install_name;
    u32 current_version = 0x10000, compatibility_version = 0x10000;
    Vec<Export> exports;
    Vec<String> reexports, rpaths;
};

struct NativeState {
    Vec<NativeLibrary> libraries;
    UnorderedMap<String, NativeSymbol> symbols;
    Vec<String> rpaths;
    String sysroot;
    NativeLibrary output;
    bool dylib = false;
    u64 content = 0;
    long function_base = 0x5F0000000000;
};
NativeState& native_state() {
    static NativeState s;
    return s;
}

bool is_file(const String& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

u32 parse_version(StringView s) {
    u32 part[3] = {}, k = 0;
    for (char c : s)
        if (c == '.') {
            if (++k == 3) break;
        } else if (c >= '0' && c <= '9') part[k] = min<u32>(part[k] * 10 + u32(c - '0'), 0xffff);
    return part[0] << 16 | min<u32>(part[1], 255) << 8 | min<u32>(part[2], 255);
}

void add_export(Image& image, StringView name, bool tls = false) {
    if (!name.starts_with("$ld$")) image.exports.push_back({String(name), tls});
}
void add_objc(Image& image, StringView kind, StringView name) {
    if (kind == "class") {
        add_export(image, "_OBJC_CLASS_$_" + String(name));
        add_export(image, "_OBJC_METACLASS_$_" + String(name));
    } else add_export(image, (kind == "ivar" ? "_OBJC_IVAR_$_" : "_OBJC_EHTYPE_$_") + String(name));
}

struct MachO {
    const String& path;
    StringView bytes;

    [[noreturn]] void bad(const char* why) const { fatal("'%s': %s", path.c_str(), why); }
    [[nodiscard]] StringView part(u64 off, u64 size) const {
        if (off > bytes.size() || size > bytes.size() - off) bad("the dylib is truncated or damaged");
        return bytes.substr(usize(off), usize(size));
    }
    template <class T>
    [[nodiscard]] T read(u64 off) const {
        T v;
        std::memcpy(&v, part(off, sizeof v).data(), sizeof v);
        return v;
    }
    [[nodiscard]] u32 big(u64 off) const { return std::byteswap(read<u32>(off)); }
    [[nodiscard]] StringView text(StringView in, u64 off) const {
        if (off >= in.size()) bad("the dylib is truncated or damaged");
        StringView s = in.substr(usize(off));
        usize end = s.find('\0');
        if (end == StringView::npos) bad("the dylib is truncated or damaged");
        return s.substr(0, end);
    }
    [[nodiscard]] u64 uleb(StringView in, usize& at) const {
        u64 v = 0;
        for (u32 shift = 0; shift < 64; shift += 7) {
            if (at >= in.size()) break;
            u8 b = u8(in[at++]);
            v |= u64(b & 127) << shift;
            if (!(b & 128)) return v;
        }
        bad("the export trie of the dylib is damaged");
    }

    void slice() {
        u32 magic = read<u32>(0);
        if (magic == 0xbebafeca || magic == 0xbfbafeca) {
            bool wide = magic == 0xbfbafeca;
            u32 n = big(4);
            u64 found_off = 0, found_size = 0;
            for (u32 k = 0; k < n; ++k) {
                u64 at = 8 + u64{k} * (wide ? 32 : 20);
                if (big(at) != cpu_arm64 || (found_size && (big(at + 4) & 0xffffff) != 0)) continue;
                found_off = wide ? u64{big(at + 8)} << 32 | big(at + 12) : big(at + 8);
                found_size = wide ? u64{big(at + 16)} << 32 | big(at + 20) : big(at + 12);
            }
            if (!found_size) bad("the dylib has no arm64 code");
            bytes = part(found_off, found_size);
        }
        if (read<u32>(0) != mh_magic_64) bad("not a 64-bit Mach-O dylib");
        if (read<u32>(4) != cpu_arm64) bad("the dylib has no arm64 code");
        if (u32 type = read<u32>(12); type != mh_dylib && type != mh_dylib_stub) bad("a Mach-O file, but not a dylib");
    }

    void trie(StringView t, Image& image) const {
        if (t.empty()) return;
        Vec<u8> seen(t.size(), 0);
        Vec<Pair<usize, String>> work{{0, String()}};
        while (!work.empty()) {
            auto [node, name] = take_back(work);
            if (node >= t.size() || seen[node]) bad("the export trie of the dylib is damaged");
            seen[node] = 1;
            usize at = node;
            u64 size = uleb(t, at);
            if (size > t.size() - at) bad("the export trie of the dylib is damaged");
            if (size) {
                usize info = at;
                u64 flags = uleb(t, info);
                add_export(image, name, (flags & 3) == 1);
            }
            at += usize(size);
            if (at >= t.size()) bad("the export trie of the dylib is damaged");
            for (u32 n = u8(t[at++]); n; --n) {
                StringView edge = text(t, at);
                at += edge.size() + 1;
                u64 child = uleb(t, at);
                work.push_back({usize(child), name + String(edge)});
            }
        }
    }

    Image parse() {
        slice();
        Image image;
        u32 n = read<u32>(16);
        u64 at = 32, end = at + read<u32>(20);
        static_cast<void>(part(at, end - at));
        StringView exports, symbols, strings;
        bool named = false, has_trie = false;
        for (u32 k = 0; k < n; ++k) {
            u32 cmd = read<u32>(at), size = read<u32>(at + 4);
            if (size < 8 || size > end - at) bad("the dylib is truncated or damaged");
            StringView body = part(at, size);
            auto field = [&](u32 off) {
                if (u64{off} + 4 > size) bad("the dylib is truncated or damaged");
                return read<u32>(at + off);
            };
            auto string = [&] { return String(text(body, field(8))); };
            switch (cmd) {
                case 0xd:
                    image.install_name = string(), named = true;
                    image.current_version = field(16), image.compatibility_version = field(20);
                    break;
                case 0x8000001f: image.reexports.push_back(string()); break;
                case 0x8000001c: image.rpaths.push_back(string()); break;
                case 0x22:
                case 0x80000022: exports = part(field(40), field(44)), has_trie |= !exports.empty(); break;
                case 0x80000033: exports = part(field(8), field(12)), has_trie = true; break;
                case 0x2:
                    symbols = part(field(8), u64{field(12)} * 16);
                    strings = part(field(16), field(20));
                    break;
                default: break;
            }
            at += size;
        }
        if (!named) bad("the dylib has no install name");
        if (has_trie) trie(exports, image);
        else
            for (usize k = 0; k + 16 <= symbols.size(); k += 16) {
                u32 strx;
                std::memcpy(&strx, symbols.data() + k, 4);
                u8 type = u8(symbols[k + 4]);
                if ((type & 0xe0) || (type & 0x11) != 0x01 || !(type & 0x0e)) continue;
                add_export(image, text(strings, strx));
            }
        return image;
    }
};

struct Json {
    String text;
    Vec<Json> items;
    Vec<Pair<String, Json>> fields;

    [[nodiscard]] const Json* get(StringView key) const {
        for (const auto& [name, value] : fields)
            if (name == key) return &value;
        return nullptr;
    }
    [[nodiscard]] const Vec<Json>& list(StringView key) const {
        static const Vec<Json> none;
        const Json* j = get(key);
        return j ? j->items : none;
    }
};

struct JsonReader {
    const String& path;
    StringView in;
    usize at = 0;

    [[noreturn]] void bad() const { fatal("'%s': the text stub is truncated or damaged", path.c_str()); }
    char peek() {
        while (at < in.size() && (in[at] == ' ' || in[at] == '\n' || in[at] == '\r' || in[at] == '\t')) ++at;
        if (at == in.size()) bad();
        return in[at];
    }
    bool eat(char c) {
        if (peek() != c) return false;
        ++at;
        return true;
    }
    String quoted() {
        if (!eat('"')) bad();
        String s;
        for (;;) {
            if (at >= in.size()) bad();
            char c = in[at++];
            if (c == '"') return s;
            if (c == '\\') {
                if (at >= in.size()) bad();
                c = in[at++];
            }
            s += c;
        }
    }
    Json value(int depth = 0) {
        if (depth > max_depth) bad();
        Json j;
        if (eat('{')) {
            if (eat('}')) return j;
            do {
                String key = quoted();
                if (!eat(':')) bad();
                j.fields.push_back({std::move(key), value(depth + 1)});
            } while (eat(','));
            if (!eat('}')) bad();
        } else if (eat('[')) {
            if (eat(']')) return j;
            do j.items.push_back(value(depth + 1));
            while (eat(','));
            if (!eat(']')) bad();
        } else if (peek() == '"') j.text = quoted();
        else
            while (at < in.size() && StringView(",]} \n\r\t").find(in[at]) == StringView::npos) j.text += in[at++];
        return j;
    }
};

bool arm64_target(const Vec<String>& targets, bool e) {
    return contains(targets, String(e ? "arm64e-macos" : "arm64-macos"));
}

Image json_image(const Json& lib) {
    Image image;
    Vec<String> all;
    for (const Json& t : lib.list("target_info"))
        if (const Json* name = t.get("target")) all.push_back(name->text);
    bool e = !arm64_target(all, false);
    auto applies = [&](const Json& entry) {
        const Json* targets = entry.get("targets");
        if (!targets) return true;
        Vec<String> names;
        for (const Json& t : targets->items) names.push_back(t.text);
        return arm64_target(names, e);
    };
    for (const Json& n : lib.list("install_names"))
        if (const Json* name = n.get("name"); name && applies(n)) image.install_name = name->text;
    for (const Json& v : lib.list("current_versions"))
        if (const Json* version = v.get("version"); version && applies(v))
            image.current_version = parse_version(version->text);
    for (const Json& v : lib.list("compatibility_versions"))
        if (const Json* version = v.get("version"); version && applies(v))
            image.compatibility_version = parse_version(version->text);
    for (const Json& r : lib.list("reexported_libraries"))
        if (applies(r))
            for (const Json& n : r.list("names")) image.reexports.push_back(n.text);
    for (const Json& r : lib.list("rpaths"))
        if (applies(r))
            for (const Json& n : r.list("paths")) image.rpaths.push_back(n.text);
    for (const char* section : {"exported_symbols", "reexported_symbols"})
        for (const Json& entry : lib.list(section)) {
            if (!applies(entry)) continue;
            for (const char* part : {"data", "text"}) {
                const Json* p = entry.get(part);
                if (!p) continue;
                for (const char* kind : {"global", "weak"})
                    for (const Json& s : p->list(kind)) add_export(image, s.text);
                for (const Json& s : p->list("thread_local")) add_export(image, s.text, true);
                for (const Json& s : p->list("objc_class")) add_objc(image, "class", s.text);
                for (const Json& s : p->list("objc_eh_type")) add_objc(image, "eh", s.text);
                for (const Json& s : p->list("objc_ivar")) add_objc(image, "ivar", s.text);
            }
        }
    return image;
}

struct YamlReader {
    const String& path;
    StringView in;
    usize at = 0;

    [[noreturn]] void bad() const { fatal("'%s': the text stub is truncated or damaged", path.c_str()); }
    void spaces() {
        while (at < in.size() && (in[at] == ' ' || in[at] == '\t' || in[at] == '\r')) ++at;
    }
    void blank() {
        while (at < in.size() && (in[at] == ' ' || in[at] == '\t' || in[at] == '\r' || in[at] == '\n')) ++at;
    }
    String scalar(StringView stop) {
        String s;
        if (at < in.size() && (in[at] == '\'' || in[at] == '"')) {
            char quote = in[at++];
            for (;;) {
                if (at >= in.size()) bad();
                char c = in[at++];
                if (c == quote) {
                    if (quote == '\'' && at < in.size() && in[at] == quote) ++at;
                    else return s;
                }
                s += c;
            }
        }
        while (at < in.size() && stop.find(in[at]) == StringView::npos) s += in[at++];
        while (!s.empty() && (s.back() == ' ' || s.back() == '\r')) s.pop_back();
        return s;
    }
    Vec<String> flow() {
        Vec<String> out;
        ++at;
        for (;;) {
            blank();
            if (at >= in.size()) bad();
            if (in[at] == ']') break;
            out.push_back(scalar(",]\n"));
            blank();
            if (at >= in.size()) bad();
            if (in[at] == ',') ++at;
            else if (in[at] != ']') bad();
        }
        ++at;
        return out;
    }

    Vec<Image> images() {
        struct Doc {
            Image image;
            Vec<String> targets;
            struct Item {
                String section, key;
                Vec<String> targets, values;
            };
            Vec<Item> items;
            usize item = 0;
        };
        Vec<Image> out;
        Doc doc;
        String section;
        Vec<String> item_targets;
        bool open = false;
        auto finish = [&] {
            if (!open) return;
            open = false;
            bool e = !arm64_target(doc.targets, false);
            for (const Doc::Item& i : doc.items) {
                if (!arm64_target(i.targets, e)) continue;
                for (const String& v : i.values) {
                    if (i.section == "reexported-libraries" && i.key == "libraries") doc.image.reexports.push_back(v);
                    else if (i.section == "rpaths" && i.key == "paths") doc.image.rpaths.push_back(v);
                    else if (i.section != "exports" && i.section != "reexports") continue;
                    else if (i.key == "symbols" || i.key == "weak-symbols") add_export(doc.image, v);
                    else if (i.key == "thread-local-symbols") add_export(doc.image, v, true);
                    else if (i.key == "objc-classes") add_objc(doc.image, "class", v);
                    else if (i.key == "objc-eh-types") add_objc(doc.image, "eh", v);
                    else if (i.key == "objc-ivars") add_objc(doc.image, "ivar", v);
                }
            }
            if (doc.image.install_name.empty()) bad();
            out.push_back(std::move(doc.image));
        };
        for (;;) {
            blank();
            if (at >= in.size()) break;
            usize line = in.rfind('\n', at);
            usize column = line == StringView::npos ? at : at - line - 1;
            if (column == 0 && (in.substr(at).starts_with("---") || in.substr(at).starts_with("..."))) {
                finish();
                if (in[at] == '-') doc = Doc{}, open = true, section.clear(), item_targets.clear();
                usize end = in.find('\n', at);
                if (in.substr(at, end == StringView::npos ? end : end - at).contains("!tapi-tbd-v"))
                    fatal("'%s': FTLC reads text stubs of version 4 and 5 only", path.c_str());
                at = end == StringView::npos ? in.size() : end + 1;
                continue;
            }
            if (!open) bad();
            bool item = in[at] == '-';
            if (item) ++at, spaces(), item_targets.clear();
            usize colon = in.find_first_of(":\n", at);
            if (colon == StringView::npos || in[colon] != ':') bad();
            String key(in.substr(at, colon - at));
            at = colon + 1;
            spaces();
            bool below = at < in.size() && in[at] == '\n';
            blank();
            if (column == 0) section = key;
            if (at < in.size() && in[at] == '[') {
                Vec<String> values = flow();
                if (column == 0 && key == "targets") doc.targets = std::move(values);
                else if (key == "targets") item_targets = std::move(values);
                else doc.items.push_back({section, key, item_targets, std::move(values)});
            } else if (!below) {
                String value = scalar("\n");
                if (column == 0 && key == "install-name") doc.image.install_name = value;
                else if (column == 0 && key == "current-version") doc.image.current_version = parse_version(value);
                else if (column == 0 && key == "compatibility-version")
                    doc.image.compatibility_version = parse_version(value);
            }
        }
        finish();
        return out;
    }
};

Vec<Image> read_images(const String& path) {
    String bytes;
    if (!read_regular_file(path, bytes)) fatal("cannot read '%s': %s", path.c_str(), std::strerror(errno));
    usize first = bytes.find_first_not_of(" \t\r\n");
    Vec<Image> images;
    if (first != String::npos && bytes[first] == '{') {
        Json root = JsonReader{path, bytes}.value();
        const Json* main = root.get("main_library");
        if (!main) fatal("'%s': not a text stub", path.c_str());
        images.push_back(json_image(*main));
        for (const Json& lib : root.list("libraries")) images.push_back(json_image(lib));
        if (images[0].install_name.empty()) fatal("'%s': the text stub has no install name", path.c_str());
    } else if (StringView(bytes).starts_with("---")) images = YamlReader{path, bytes}.images();
    else images.push_back(MachO{path, bytes}.parse());
    if (images.empty()) fatal("'%s': the text stub is empty", path.c_str());
    return images;
}

String xcrun_sdk_path() {
    int fds[2];
    if (pipe(fds) != 0) return {};
    char name[] = "xcrun", flag[] = "--show-sdk-path";
    char* argv[] = {name, flag, nullptr};
    posix_spawn_file_actions_t moves;
    posix_spawn_file_actions_init(&moves);
    posix_spawn_file_actions_adddup2(&moves, fds[1], 1);
    pid_t pid = 0;
    int failed = posix_spawnp(&pid, name, &moves, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&moves);
    close(fds[1]);
    String out;
    if (!failed) {
        read_fd(fds[0], out, true);
        int status = 0;
        waitpid(pid, &status, 0);
        if (status) out.clear();
    }
    close(fds[0]);
    while (!out.empty() && (out.back() == '\n' || out.back() == '/')) out.pop_back();
    return out;
}

const String& sdk_root(const NativeSearch& search) {
    String& root = native_state().sysroot;
    if (!root.empty()) return root;
    if (!search.sysroot.empty()) root = search.sysroot;
    else if (const char* env = getenv("SDKROOT"); env && *env) root = env;
    else root = xcrun_sdk_path();
    if (root.empty())
        fatal("cannot find the macOS SDK, which the system libraries are linked from: set SDKROOT or give -isysroot");
    while (root.size() > 1 && root.back() == '/') root.pop_back();
    return root;
}

String parent_dir(const String& path) {
    usize slash = path.rfind('/');
    return slash == String::npos ? String(".") : path.substr(0, slash);
}

struct Collector {
    const NativeSearch& search;
    u32 library;
    bool weak;
    StringSet visited{};

    String find(const String& name, const Image& from, const String& dir) {
        auto in_loader = [&](const String& p) {
            return p.starts_with("@loader_path") ? dir + p.substr(12)
                : p.starts_with("@executable_path") ? dir + p.substr(16)
                                                    : p;
        };
        if (name.starts_with("@rpath/")) {
            for (const Vec<String>* paths : {&from.rpaths, &native_state().rpaths})
                for (const String& r : *paths)
                    if (String p = in_loader(r) + name.substr(6); is_file(p)) return p;
        } else if (name.starts_with("@")) {
            if (String p = in_loader(name); is_file(p)) return p;
        } else {
            if (is_file(name)) return name;
            String stem = name.ends_with(".dylib") ? name.substr(0, name.size() - 6) : name;
            const String& root = sdk_root(search);
            for (const String& p : {root + stem + ".tbd", root + name + ".tbd", root + name})
                if (is_file(p)) return p;
        }
        String beside = dir + "/" + name.substr(name.rfind('/') + 1);
        return is_file(beside) ? beside : String();
    }

    void take(const Image& image, const Vec<Image>& inlined, const String& path, int depth) {
        for (const Export& e : image.exports)
            if (e.name.size() > 1 && e.name[0] == '_')
                native_state().symbols.try_emplace(e.name.substr(1), NativeSymbol{library, weak, e.tls});
        for (const String& name : image.reexports) {
            if (depth > max_depth || !visited.insert(name).second) continue;
            auto it = std::ranges::find(inlined, name, &Image::install_name);
            if (it != inlined.end()) {
                take(*it, inlined, path, depth + 1);
                continue;
            }
            String found = find(name, image, parent_dir(path));
            if (found.empty())
                fatal("'%s' re-exports '%s', which is not found", path.c_str(), name.c_str());
            Vec<Image> images = read_images(found);
            take(images[0], images, found, depth + 1);
        }
    }
};

void load_library(const String& path, bool weak, const NativeSearch& search) {
    Vec<Image> images = read_images(path);
    Vec<NativeLibrary>& libraries = native_state().libraries;
    auto it = std::ranges::find(libraries, images[0].install_name, &NativeLibrary::install_name);
    u32 library = u32(it - libraries.begin());
    if (it != libraries.end()) {
        if (!weak || it->weak) return;
        it->weak = true;
        for (auto& [name, symbol] : native_state().symbols)
            if (symbol.library == library) symbol.weak = true;
        return;
    }
    libraries.push_back(
        {images[0].install_name, images[0].current_version, images[0].compatibility_version, weak}
    );
    Collector{search, library, weak}.take(images[0], images, path, 0);
}

}

bool native_add(NativeKind kind, const String& name, bool weak, const NativeSearch& search) {
    String path;
    auto found = [&](const String& p) {
        if (!is_file(p)) return false;
        path = p;
        return true;
    };
    if (kind == NativeKind::File) {
        if (!found(name)) fatal("cannot read '%s': %s", name.c_str(), "no such file");
    } else if (kind == NativeKind::Framework) {
        String file = name + ".framework/" + name;
        auto in = [&](const String& dir) { return found(dir + "/" + file + ".tbd") || found(dir + "/" + file); };
        bool ok = any_of(search.framework_dirs, in) || in(sdk_root(search) + "/Library/Frameworks")
            || in(sdk_root(search) + "/System/Library/Frameworks") || in("/Library/Frameworks");
        if (!ok) fatal("-framework %s: framework not found (give its directory with -F)", name.c_str());
    } else {
        bool exact = name.starts_with(':');
        String stem = exact ? name.substr(1) : "lib" + name;
        auto in = [&](const String& dir) {
            if (exact) return found(dir + "/" + stem);
            return found(dir + "/" + stem + ".tbd") || found(dir + "/" + stem + ".dylib");
        };
        for (const String& dir : search.lib_dirs) {
            if (in(dir)) break;
            if (!exact && is_file(dir + "/" + stem + ".a")) return false;
        }
        if (path.empty() && !in(sdk_root(search) + "/usr/lib") && !in(sdk_root(search) + "/usr/local/lib")
            && !in("/usr/local/lib"))
            fatal("-l%s: library not found (give its directory with -L)", name.c_str());
        if (path.ends_with(".a")) return false;
    }
    load_library(path, weak, search);
    return true;
}

void native_add_rpath(const String& path) {
    if (!contains(native_state().rpaths, path)) native_state().rpaths.push_back(path);
}

void native_set_output(NativeLibrary library) {
    native_state().output = std::move(library), native_state().dylib = true;
}

void native_place_functions(u64 content) {
    constexpr long first = 0x500000000000, step = 1 << 21, places = 1 << 21;
    NativeState& s = native_state();
    s.content = fnv1a(s.output.install_name, content);
    s.function_base = first + long((s.content ^ s.content >> 32) % places) * step;
}

u64 native_content() { return native_state().content; }

bool native_linking() { return native_state().dylib || !native_state().libraries.empty(); }

const NativeLibrary* native_output() { return native_state().dylib ? &native_state().output : nullptr; }

long native_function_base() { return native_state().function_base; }

const NativeSymbol* native_symbol(StringView name) {
    const auto& symbols = native_state().symbols;
    auto it = symbols.find(String(name));
    return it == symbols.end() ? nullptr : &it->second;
}

const Vec<NativeLibrary>& native_libraries() { return native_state().libraries; }

const Vec<String>& native_rpaths() { return native_state().rpaths; }

}
