#include "Android/AndroidManifest.h"
#include <cctype>
#include <map>
#include <vector>
#include <algorithm>

namespace BE {
namespace Android {

namespace {
    // Android's attribute resource ids (android.R.attr) - the binary manifest refers to attributes by them
    const std::map<std::string, uint32_t> kAttrIds = {
        { "theme", 0x01010000 }, { "label", 0x01010001 }, { "icon", 0x01010002 }, { "name", 0x01010003 },
        { "hasCode", 0x0101000c }, { "debuggable", 0x0101000f }, { "exported", 0x01010010 },
        { "launchMode", 0x0101001d }, { "screenOrientation", 0x0101001e }, { "configChanges", 0x0101001f },
        { "value", 0x01010024 }, { "minSdkVersion", 0x0101020c }, { "versionCode", 0x0101021b },
        { "versionName", 0x0101021c }, { "targetSdkVersion", 0x01010270 }, { "hardwareAccelerated", 0x010102d3 },
        { "isGame", 0x010103f4 }, { "extractNativeLibs", 0x010104ea },
        { "authorities", 0x01010018 }, { "required", 0x0101028e },
    };
    const char* kAndroidNs = "http://schemas.android.com/apk/res/android";

    enum ValueType : uint8_t { kString = 0x03, kIntDec = 0x10, kIntHex = 0x11, kBool = 0x12 };
    struct Attr { bool android; std::string name; ValueType type; std::string text; uint32_t number; };
    struct Element { std::string name; std::vector<Attr> attrs; std::vector<Element> children; };

    Attr Str(const std::string& name, const std::string& v, bool android = true) { return { android, name, kString, v, 0 }; }
    Attr Int(const std::string& name, uint32_t v) { return { true, name, kIntDec, "", v }; }
    Attr Hex(const std::string& name, uint32_t v) { return { true, name, kIntHex, "", v }; }
    Attr Bool(const std::string& name, bool v) { return { true, name, kBool, "", v ? 0xFFFFFFFFu : 0u }; }

    // UTF-8 -> UTF-16 (a game's name can have any letters); bad bytes become U+FFFD
    std::vector<uint16_t> Utf16(const std::string& s)
    {
        std::vector<uint16_t> out;
        for (size_t i = 0; i < s.size() && out.size() < 0x7FF0;) {
            unsigned char c = (unsigned char)s[i];
            uint32_t cp = 0xFFFD;
            size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
            if (n == 0 || i + n > s.size()) { ++i; out.push_back(0xFFFD); continue; }
            cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
            for (size_t k = 1; k < n; ++k) cp = cp << 6 | ((unsigned char)s[i + k] & 0x3F);
            i += n;
            if (cp >= 0x10000) { cp -= 0x10000; out.push_back((uint16_t)(0xD800 + (cp >> 10))); out.push_back((uint16_t)(0xDC00 + (cp & 0x3FF))); }
            else out.push_back((uint16_t)cp);
        }
        return out;
    }

    struct Writer {
        std::vector<std::string> strings;            // android attribute names first (they line up with the resource map)
        size_t attrNames = 0;

        uint32_t Index(const std::string& s)
        {
            for (size_t i = 0; i < strings.size(); ++i) if (strings[i] == s) return (uint32_t)i;
            strings.push_back(s);
            return (uint32_t)strings.size() - 1;
        }
        void Collect(const Element& e)
        {
            for (const Attr& a : e.attrs)
                if (a.android && kAttrIds.count(a.name)) {
                    bool have = false;
                    for (size_t i = 0; i < attrNames; ++i) have = have || strings[i] == a.name;
                    if (!have) { strings.insert(strings.begin() + (std::ptrdiff_t)attrNames, a.name); ++attrNames; }
                }
            for (const Element& c : e.children) Collect(c);
        }

        static void U16(Bytes& b, uint32_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
        static void U32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (i * 8))); }
        static void Header(Bytes& b, uint16_t type, uint16_t headerSize, uint32_t size) { U16(b, type); U16(b, headerSize); U32(b, size); }

        Bytes StringPool()
        {
            Bytes data, offsets;
            for (const std::string& s : strings) {
                std::vector<uint16_t> u = Utf16(s);
                U32(offsets, (uint32_t)data.size());
                U16(data, (uint32_t)u.size());               // UTF-16: length in units, the units, a 0
                for (uint16_t c : u) U16(data, c);
                U16(data, 0);
            }
            while (data.size() % 4) data.push_back(0);
            Bytes chunk;
            uint32_t headerSize = 28, stringsStart = headerSize + (uint32_t)offsets.size();
            Header(chunk, 0x0001, (uint16_t)headerSize, stringsStart + (uint32_t)data.size());
            U32(chunk, (uint32_t)strings.size()); U32(chunk, 0); U32(chunk, 0);   // strings, styles, flags (UTF-16)
            U32(chunk, stringsStart); U32(chunk, 0);
            chunk.insert(chunk.end(), offsets.begin(), offsets.end());
            chunk.insert(chunk.end(), data.begin(), data.end());
            return chunk;
        }
        Bytes ResourceMap()
        {
            Bytes chunk;
            Header(chunk, 0x0180, 8, 8 + 4 * (uint32_t)attrNames);
            for (size_t i = 0; i < attrNames; ++i) U32(chunk, kAttrIds.at(strings[i]));
            return chunk;
        }
        void Node(Bytes& out, uint16_t type, uint32_t size) { Header(out, type, 16, size); U32(out, 1); U32(out, 0xFFFFFFFFu); }
        void Write(Bytes& out, const Element& e)
        {
            uint32_t ns = Index(kAndroidNs);
            Node(out, 0x0102, 16 + 20 + 20 * (uint32_t)e.attrs.size());
            U32(out, 0xFFFFFFFFu); U32(out, Index(e.name));
            U16(out, 20); U16(out, 20); U16(out, (uint32_t)e.attrs.size()); U16(out, 0); U16(out, 0); U16(out, 0);
            // attributes sorted by resource id (Android looks them up that way); plain ones after
            std::vector<const Attr*> sorted;
            for (const Attr& a : e.attrs) sorted.push_back(&a);
            auto id = [](const Attr* a) { return a->android && kAttrIds.count(a->name) ? kAttrIds.at(a->name) : 0xFFFFFFFFu; };
            std::stable_sort(sorted.begin(), sorted.end(), [&](const Attr* x, const Attr* y) { return id(x) < id(y); });
            for (const Attr* a : sorted) {
                U32(out, a->android ? ns : 0xFFFFFFFFu);
                U32(out, Index(a->name));
                U32(out, a->type == kString ? Index(a->text) : 0xFFFFFFFFu);
                U16(out, 8); out.push_back(0); out.push_back(a->type);
                U32(out, a->type == kString ? Index(a->text) : a->number);
            }
            for (const Element& c : e.children) Write(out, c);
            Node(out, 0x0103, 24);
            U32(out, 0xFFFFFFFFu); U32(out, Index(e.name));
        }
    };
}

bool ValidPackageName(const std::string& name, std::string& problem)
{
    size_t parts = 0;
    size_t start = 0;
    while (start <= name.size()) {
        size_t dot = name.find('.', start);
        std::string part = name.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (part.empty() || !std::isalpha((unsigned char)part[0])) { problem = "each part must start with a letter (e.g. com.mycompany.mygame)"; return false; }
        for (char c : part)
            if (!(std::isalnum((unsigned char)c) || c == '_') || (unsigned char)c > 127) { problem = "only letters, digits, _ and dots"; return false; }
        ++parts;
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    if (parts < 2) { problem = "needs at least two parts, e.g. com.mygame"; return false; }
    return true;
}

Bytes MakeManifest(const ManifestInfo& info)
{
    // configChanges: the activity handles rotation, keyboard, size, density ... itself (the engine just resizes)
    const uint32_t configChanges = 0x0010 | 0x0020 | 0x0040 | 0x0080 | 0x0100 | 0x0200 | 0x0400 | 0x0800 | 0x1000;
    Element activity { "activity", {
        Str("name", "android.app.NativeActivity"), Bool("exported", true), Int("launchMode", 2),
        Int("screenOrientation", (uint32_t)info.orientation), Hex("configChanges", configChanges) }, {
        Element{ "meta-data", { Str("name", "android.app.lib_name"), Str("value", info.libName) }, {} },
        Element{ "intent-filter", {}, {
            Element{ "action", { Str("name", "android.intent.action.MAIN") }, {} },
            Element{ "category", { Str("name", "android.intent.category.LAUNCHER") }, {} } } } } };
    if (info.vr) {      // a VR game: the headset opens it in VR (Meta Quest + any OpenXR headset)
        activity.children[1].children.push_back(Element{ "category", { Str("name", "com.oculus.intent.category.VR") }, {} });
        activity.children[1].children.push_back(Element{ "category", { Str("name", "org.khronos.openxr.intent.category.IMMERSIVE_HMD") }, {} });
    }
    std::vector<Attr> appAttrs = { Str("label", info.label), Bool("hasCode", false), Bool("extractNativeLibs", false),
                                   Bool("isGame", true), Bool("hardwareAccelerated", true) };
    if (info.debuggable) appAttrs.push_back(Bool("debuggable", true));
    std::vector<Element> appChildren = { activity };
    if (info.vr) appChildren.push_back(Element{ "meta-data", { Str("name", "com.oculus.supportedDevices"), Str("value", "quest|quest2|questpro|quest3|quest3s") }, {} });
    Element manifest { "manifest", {
        Str("package", info.package, false), Int("versionCode", (uint32_t)info.versionCode), Str("versionName", info.versionName) }, {
        Element{ "uses-sdk", { Int("minSdkVersion", (uint32_t)info.minSdk), Int("targetSdkVersion", (uint32_t)info.targetSdk) }, {} } } };
    if (info.vr) {
        // the OpenXR loader finds the headset's runtime through these (Android 11+ hides other apps unless asked for)
        manifest.children.push_back(Element{ "uses-feature", { Str("name", "android.hardware.vr.headtracking"), Bool("required", false) }, {} });
        manifest.children.push_back(Element{ "uses-permission", { Str("name", "org.khronos.openxr.permission.OPENXR") }, {} });
        manifest.children.push_back(Element{ "uses-permission", { Str("name", "org.khronos.openxr.permission.OPENXR_SYSTEM") }, {} });
        manifest.children.push_back(Element{ "queries", {}, {
            Element{ "provider", { Str("authorities", "org.khronos.openxr.runtime_broker;org.khronos.openxr.system_runtime_broker") }, {} },
            Element{ "intent", {}, { Element{ "action", { Str("name", "org.khronos.openxr.OpenXRRuntimeService") }, {} } } },
            Element{ "intent", {}, { Element{ "action", { Str("name", "org.khronos.openxr.OpenXRApiLayerService") }, {} } } } } });
    }
    manifest.children.push_back(Element{ "application", appAttrs, appChildren });

    Writer w;
    w.Collect(manifest);
    Bytes body;
    uint32_t prefix = w.Index("android"), uri = w.Index(kAndroidNs);
    w.Node(body, 0x0100, 24); Writer::U32(body, prefix); Writer::U32(body, uri);
    w.Write(body, manifest);
    w.Node(body, 0x0101, 24); Writer::U32(body, prefix); Writer::U32(body, uri);
    Bytes pool = w.StringPool(), map = w.ResourceMap();          // after Write: every string is known
    Bytes out;
    Writer::Header(out, 0x0003, 8, 8 + (uint32_t)(pool.size() + map.size() + body.size()));
    out.insert(out.end(), pool.begin(), pool.end());
    out.insert(out.end(), map.begin(), map.end());
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

} // namespace Android
} // namespace BE
