// LinuxFolderPicker.cpp - Platform::PickFolder / PickPath on Linux: the desktop's own folder and file dialogs.
//   1. The XDG desktop portal (org.freedesktop.portal.FileChooser) - the picker of whatever desktop runs
//      (GNOME, KDE, and others with a portal), over D-Bus. libdbus is loaded when needed (every desktop has it),
//      so the editor doesn't need it to start.
//   2. A dialog program: zenity (GTK), kdialog (KDE), qarma (Qt), yad.
//   3. Neither: Unavailable - the editor shows its own folder browser.
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <dlfcn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <random>

namespace BE {
namespace Platform {

namespace {

// ---- the bits of libdbus used here (types are opaque; sizes are generous) ----
struct DBusError { const char* name; const char* message; unsigned int flags; void* padding; char spare[32]; };
struct DBusMessageIter { alignas(8) unsigned char data[128]; };
struct DBusConnection;
struct DBusMessage;
enum { kSession = 0 };
enum : int { T_STRING = 's', T_BOOL = 'b', T_ARRAY = 'a', T_VARIANT = 'v', T_ENTRY = 'e', T_BYTE = 'y', T_UINT32 = 'u', T_PATH = 'o', T_STRUCT = 'r' };

struct DBusLib {
    void* lib = nullptr;
    void (*error_init)(DBusError*);
    unsigned (*error_is_set)(const DBusError*);
    void (*error_free)(DBusError*);
    DBusConnection* (*bus_get_private)(int, DBusError*);
    const char* (*bus_get_unique_name)(DBusConnection*);
    void (*bus_add_match)(DBusConnection*, const char*, DBusError*);
    DBusMessage* (*message_new_method_call)(const char*, const char*, const char*, const char*);
    void (*message_unref)(DBusMessage*);
    void (*iter_init_append)(DBusMessage*, DBusMessageIter*);
    unsigned (*iter_append_basic)(DBusMessageIter*, int, const void*);
    unsigned (*iter_open_container)(DBusMessageIter*, int, const char*, DBusMessageIter*);
    unsigned (*iter_close_container)(DBusMessageIter*, DBusMessageIter*);
    unsigned (*iter_init)(DBusMessage*, DBusMessageIter*);
    int (*iter_get_arg_type)(DBusMessageIter*);
    void (*iter_get_basic)(DBusMessageIter*, void*);
    unsigned (*iter_next)(DBusMessageIter*);
    void (*iter_recurse)(DBusMessageIter*, DBusMessageIter*);
    DBusMessage* (*send_with_reply_and_block)(DBusConnection*, DBusMessage*, int, DBusError*);
    unsigned (*connection_read_write)(DBusConnection*, int);
    DBusMessage* (*connection_pop_message)(DBusConnection*);
    unsigned (*message_is_signal)(DBusMessage*, const char*, const char*);
    const char* (*message_get_path)(DBusMessage*);
    void (*connection_close)(DBusConnection*);
    void (*connection_unref)(DBusConnection*);

    bool Load()
    {
        lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        bool ok = true;
        auto get = [&](auto& fn, const char* name) { fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(dlsym(lib, name)); ok = ok && fn; };
        get(error_init, "dbus_error_init"); get(error_is_set, "dbus_error_is_set"); get(error_free, "dbus_error_free");
        get(bus_get_private, "dbus_bus_get_private"); get(bus_get_unique_name, "dbus_bus_get_unique_name");
        get(bus_add_match, "dbus_bus_add_match"); get(message_new_method_call, "dbus_message_new_method_call");
        get(message_unref, "dbus_message_unref"); get(iter_init_append, "dbus_message_iter_init_append");
        get(iter_append_basic, "dbus_message_iter_append_basic"); get(iter_open_container, "dbus_message_iter_open_container");
        get(iter_close_container, "dbus_message_iter_close_container"); get(iter_init, "dbus_message_iter_init");
        get(iter_get_arg_type, "dbus_message_iter_get_arg_type"); get(iter_get_basic, "dbus_message_iter_get_basic");
        get(iter_next, "dbus_message_iter_next"); get(iter_recurse, "dbus_message_iter_recurse");
        get(send_with_reply_and_block, "dbus_connection_send_with_reply_and_block");
        get(connection_read_write, "dbus_connection_read_write"); get(connection_pop_message, "dbus_connection_pop_message");
        get(message_is_signal, "dbus_message_is_signal"); get(message_get_path, "dbus_message_get_path");
        get(connection_close, "dbus_connection_close"); get(connection_unref, "dbus_connection_unref");
        return ok;
    }
};

// "file:///home/me/My%20Games" -> "/home/me/My Games"
std::string FromFileUri(const std::string& uri)
{
    if (uri.rfind("file://", 0) != 0) return "";
    std::string out;
    for (size_t i = 7; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size() && isxdigit((unsigned char)uri[i + 1]) && isxdigit((unsigned char)uri[i + 2])) {
            out += (char)strtol(uri.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else out += uri[i];
    }
    return out;
}

// One {sv} entry of the options dictionary
void AddOption(DBusLib& d, DBusMessageIter* dict, const char* key, int type, const char* sig, const void* value)
{
    DBusMessageIter entry, var;
    d.iter_open_container(dict, T_ENTRY, nullptr, &entry);
    d.iter_append_basic(&entry, T_STRING, &key);
    d.iter_open_container(&entry, T_VARIANT, sig, &var);
    d.iter_append_basic(&var, type, value);
    d.iter_close_container(&entry, &var);
    d.iter_close_container(dict, &entry);
}

PickResult PortalPick(PickKind kind, const std::string& title, const std::string& start, std::string& picked,
                      const std::string& filterName, const std::string& extension, const std::string& suggested)
{
    static DBusLib d;
    static bool loaded = d.Load();
    if (!loaded) return PickResult::Unavailable;

    DBusError err;
    d.error_init(&err);
    DBusConnection* bus = d.bus_get_private(kSession, &err);
    if (!bus) { d.error_free(&err); return PickResult::Unavailable; }
    struct Closer { DBusLib& d; DBusConnection* c; ~Closer() { d.connection_close(c); d.connection_unref(c); } } closer { d, bus };

    // The portal answers with a "Response" signal on a request object named after us + a token we choose.
    // Listen for it before asking, so the answer can't be missed.
    std::string token = "brick" + std::to_string(std::random_device()() % 1000000000u);
    std::string sender = d.bus_get_unique_name(bus) ? d.bus_get_unique_name(bus) : "";
    if (!sender.empty() && sender[0] == ':') sender.erase(0, 1);
    for (char& c : sender) if (c == '.') c = '_';
    std::string expected = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
    auto listen = [&](const std::string& path) {
        std::string rule = "type='signal',interface='org.freedesktop.portal.Request',member='Response',path='" + path + "'";
        d.bus_add_match(bus, rule.c_str(), &err);
        if (d.error_is_set(&err)) d.error_free(&err);
    };
    listen(expected);

    DBusMessage* call = d.message_new_method_call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                                  "org.freedesktop.portal.FileChooser",
                                                  kind == PickKind::SaveFile ? "SaveFile" : "OpenFile");
    if (!call) return PickResult::Unavailable;
    DBusMessageIter args, dict;
    d.iter_init_append(call, &args);
    const char* parent = "";                     // (no window handle: the dialog still opens on top)
    const char* titleC = title.c_str();
    d.iter_append_basic(&args, T_STRING, &parent);
    d.iter_append_basic(&args, T_STRING, &titleC);
    d.iter_open_container(&args, T_ARRAY, "{sv}", &dict);
    const char* tokenC = token.c_str();
    uint32_t yes = 1;
    AddOption(d, &dict, "handle_token", T_STRING, "s", &tokenC);
    if (kind == PickKind::Folder) AddOption(d, &dict, "directory", T_BOOL, "b", &yes);   // pick a folder (portal version 3+)
    AddOption(d, &dict, "modal", T_BOOL, "b", &yes);
    if (kind == PickKind::SaveFile && !suggested.empty()) { const char* n = suggested.c_str(); AddOption(d, &dict, "current_name", T_STRING, "s", &n); }
    if (kind != PickKind::Folder && !extension.empty()) {        // filters: a(sa(us)) - one filter, a glob pattern
        DBusMessageIter entry, var, list, filter, patterns, pattern;
        const char* key = "filters";
        std::string label = filterName.empty() ? extension : filterName, glob = "*" + extension;
        const char* labelC = label.c_str();
        const char* globC = glob.c_str();
        uint32_t globKind = 0;
        d.iter_open_container(&dict, T_ENTRY, nullptr, &entry);
        d.iter_append_basic(&entry, T_STRING, &key);
        d.iter_open_container(&entry, T_VARIANT, "a(sa(us))", &var);
        d.iter_open_container(&var, T_ARRAY, "(sa(us))", &list);
        d.iter_open_container(&list, T_STRUCT, nullptr, &filter);
        d.iter_append_basic(&filter, T_STRING, &labelC);
        d.iter_open_container(&filter, T_ARRAY, "(us)", &patterns);
        d.iter_open_container(&patterns, T_STRUCT, nullptr, &pattern);
        d.iter_append_basic(&pattern, T_UINT32, &globKind);
        d.iter_append_basic(&pattern, T_STRING, &globC);
        d.iter_close_container(&patterns, &pattern);
        d.iter_close_container(&filter, &patterns);
        d.iter_close_container(&list, &filter);
        d.iter_close_container(&var, &list);
        d.iter_close_container(&entry, &var);
        d.iter_close_container(&dict, &entry);
    }
    if (!start.empty()) {                                        // current_folder: a null-terminated byte array
        DBusMessageIter entry, var, bytes;
        const char* key = "current_folder";
        d.iter_open_container(&dict, T_ENTRY, nullptr, &entry);
        d.iter_append_basic(&entry, T_STRING, &key);
        d.iter_open_container(&entry, T_VARIANT, "ay", &var);
        d.iter_open_container(&var, T_ARRAY, "y", &bytes);
        for (size_t i = 0; i <= start.size(); ++i) { unsigned char b = i < start.size() ? (unsigned char)start[i] : 0; d.iter_append_basic(&bytes, T_BYTE, &b); }
        d.iter_close_container(&var, &bytes);
        d.iter_close_container(&entry, &var);
        d.iter_close_container(&dict, &entry);
    }
    d.iter_close_container(&args, &dict);

    DBusMessage* reply = d.send_with_reply_and_block(bus, call, 10000, &err);
    d.message_unref(call);
    if (!reply) {                                                // no portal, or no picker behind it
        d.error_free(&err);
        return PickResult::Unavailable;
    }
    std::string handle;
    DBusMessageIter it;
    if (d.iter_init(reply, &it) && d.iter_get_arg_type(&it) == T_PATH) { const char* h = nullptr; d.iter_get_basic(&it, &h); if (h) handle = h; }
    d.message_unref(reply);
    if (!handle.empty() && handle != expected) listen(handle);   // (old portals pick the name themselves)

    // wait for the person to choose
    while (d.connection_read_write(bus, 250)) {
        while (DBusMessage* m = d.connection_pop_message(bus)) {
            const char* path = d.message_get_path(m);
            bool ours = d.message_is_signal(m, "org.freedesktop.portal.Request", "Response") && path &&
                        (expected == path || handle == path);
            if (!ours) { d.message_unref(m); continue; }
            uint32_t response = 2;
            std::string uri;
            DBusMessageIter a;
            if (d.iter_init(m, &a) && d.iter_get_arg_type(&a) == T_UINT32) {
                d.iter_get_basic(&a, &response);
                if (d.iter_next(&a) && d.iter_get_arg_type(&a) == T_ARRAY) {      // results: a{sv}
                    DBusMessageIter results;
                    d.iter_recurse(&a, &results);
                    while (d.iter_get_arg_type(&results) == T_ENTRY) {
                        DBusMessageIter entry, var;
                        d.iter_recurse(&results, &entry);
                        const char* key = nullptr;
                        d.iter_get_basic(&entry, &key);
                        d.iter_next(&entry);
                        d.iter_recurse(&entry, &var);
                        if (key && !strcmp(key, "uris") && d.iter_get_arg_type(&var) == T_ARRAY) {
                            DBusMessageIter uris;
                            d.iter_recurse(&var, &uris);
                            if (d.iter_get_arg_type(&uris) == T_STRING) { const char* u = nullptr; d.iter_get_basic(&uris, &u); if (u) uri = u; }
                        }
                        d.iter_next(&results);
                    }
                }
            }
            d.message_unref(m);
            if (response == 1) return PickResult::Cancelled;
            if (response != 0) return PickResult::Unavailable;   // the portal couldn't show it - try something else
            picked = FromFileUri(uri);
            return picked.empty() ? PickResult::Cancelled : PickResult::Picked;
        }
    }
    return PickResult::Unavailable;                              // the connection went away
}

// zenity / kdialog / qarma / yad: print the path, exit code 0 = chosen, 1 = cancelled
PickResult ProgramPick(PickKind kind, const std::string& title, const std::string& start, std::string& picked,
                       const std::string& filterName, const std::string& extension, const std::string& suggested)
{
    std::string dir = start.empty() ? "" : (start.back() == '/' ? start : start + "/");
    std::string initial = kind == PickKind::SaveFile ? dir + suggested : dir;
    std::string zenityKind = kind == PickKind::Folder ? " --directory" : kind == PickKind::SaveFile ? " --save --confirm-overwrite" : "";
    std::string zenityFilter = kind != PickKind::Folder && !extension.empty()
        ? " --file-filter=" + QuoteArg((filterName.empty() ? extension : filterName) + " | *" + extension) + " --file-filter=" + QuoteArg("All files | *") : "";
    std::string kdeFilter = extension.empty() ? "" : " " + QuoteArg("*" + extension + "|" + (filterName.empty() ? extension : filterName));
    std::string kde = kind == PickKind::Folder ? " --getexistingdirectory " + QuoteArg(start.empty() ? "." : start)
                    : kind == PickKind::SaveFile ? " --getsavefilename " + QuoteArg(initial.empty() ? "." : initial) + kdeFilter
                    : " --getopenfilename " + QuoteArg(start.empty() ? "." : start) + kdeFilter;
    std::string yadKind = kind == PickKind::Folder ? " --directory" : kind == PickKind::SaveFile ? " --save --confirm-overwrite" : "";
    struct Tool { const char* name; std::string args; };
    const Tool tools[] = {
        { "zenity",  " --file-selection" + zenityKind + zenityFilter + " --title=" + QuoteArg(title) + (initial.empty() ? "" : " --filename=" + QuoteArg(initial)) },
        { "kdialog", kde + " --title " + QuoteArg(title) },
        { "qarma",   " --file-selection" + zenityKind + zenityFilter + " --title=" + QuoteArg(title) + (initial.empty() ? "" : " --filename=" + QuoteArg(initial)) },
        { "yad",     " --file" + yadKind + " --title=" + QuoteArg(title) + (initial.empty() ? "" : " --filename=" + QuoteArg(initial)) },
    };
    for (const Tool& t : tools) {
        std::string exe = FindProgram(t.name);
        if (exe.empty()) continue;
        FILE* p = popen((QuoteArg(exe) + t.args + " 2>/dev/null").c_str(), "r");
        if (!p) continue;
        std::string out;
        char buf[512];
        while (fgets(buf, sizeof(buf), p)) out += buf;
        int status = pclose(p);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0 && !out.empty()) { picked = out; return PickResult::Picked; }
        return PickResult::Cancelled;                            // it ran: the person closed it
    }
    return PickResult::Unavailable;
}

} // namespace

PickResult PickPath(PickKind kind, const std::string& title, const std::string& startFolder, std::string& picked,
                    const std::string& filterName, const std::string& extension, const std::string& suggestedName)
{
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) return PickResult::Unavailable;
    PickResult r = PortalPick(kind, title, startFolder, picked, filterName, extension, suggestedName);
    if (r == PickResult::Unavailable) r = ProgramPick(kind, title, startFolder, picked, filterName, extension, suggestedName);
    if (r == PickResult::Picked && kind == PickKind::SaveFile && !extension.empty() &&
        (picked.size() < extension.size() || picked.compare(picked.size() - extension.size(), extension.size(), extension) != 0))
        picked += extension;                                     // some dialogs don't add it
    return r;
}

PickResult PickFolder(const std::string& title, const std::string& startFolder, std::string& picked)
{
    return PickPath(PickKind::Folder, title, startFolder, picked);
}

} // namespace Platform
} // namespace BE
