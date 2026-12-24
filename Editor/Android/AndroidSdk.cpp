#include "Android/AndroidSdk.h"
#include "Android/AndroidCrypto.h"
#include "Platform/Platform.h"
#include "Core/Files.h"
#include "Core/Log.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <chrono>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#endif

extern "C" char* stbi_zlib_decode_noheader_malloc(const char* buffer, int len, int* outlen);   // stb_image's inflate

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace BE {
namespace Android {

namespace {
    // Google's package list and downloads. BRICK_ANDROID_REPOSITORY points somewhere else (a mirror, or tests).
    std::string Repository()
    {
        const char* env = std::getenv("BRICK_ANDROID_REPOSITORY");
        return env && *env ? env : "https://dl.google.com/android/repository/";
    }

    std::string HostOs() { return std::strcmp(Platform::Name(), "Windows") == 0 ? "windows" : "linux"; }

    Json ReadJson(const std::string& path)
    {
        std::string text;
        if (!Files::ReadAll(path, text)) return Json::object();
        Json j = Json::parse(text, nullptr, false);
        return j.is_discarded() ? Json::object() : j;
    }
    bool WriteJson(const std::string& path, const Json& j) { return Files::WriteAtomic(path, j.dump(2) + "\n"); }

    std::string AcceptedFile()  { return SdkDirectory() + "/brick-accepted.json"; }
    std::string InstalledFile() { return SdkDirectory() + "/brick-installed.json"; }
    std::string LicenseText(const std::string& id) { return SdkDirectory() + "/brick-licenses/" + id + ".txt"; }

    std::string Unescape(std::string s)
    {
        const std::pair<const char*, const char*> kEntities[] = { { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" }, { "&#xD;", "" }, { "&#13;", "" }, { "&amp;", "&" } };
        for (auto& e : kEntities) {
            size_t at = 0;
            while ((at = s.find(e.first, at)) != std::string::npos) { s.replace(at, std::strlen(e.first), e.second); at += std::strlen(e.second); }
        }
        return s;
    }
    std::string Trim(const std::string& s)
    {
        size_t b = s.find_first_not_of(" \t\r\n"), e = s.find_last_not_of(" \t\r\n");
        return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
    }
    // The text between <tag ...> and </tag> (first one from 'from'), "" if missing
    std::string Inner(const std::string& xml, const std::string& tag, size_t from = 0, size_t* endOut = nullptr)
    {
        size_t b = from;
        for (;;) {
            b = xml.find("<" + tag, b);
            if (b == std::string::npos) return std::string();
            char next = b + 1 + tag.size() < xml.size() ? xml[b + 1 + tag.size()] : '\0';
            if (next == '>' || next == ' ' || next == '/' || next == '\t' || next == '\n') break;
            b += 1;
        }
        size_t open = xml.find('>', b);
        if (open == std::string::npos) return std::string();
        if (xml[open - 1] == '/') { if (endOut) *endOut = open + 1; return std::string(); }
        size_t e = xml.find("</" + tag + ">", open);
        if (e == std::string::npos) return std::string();
        if (endOut) *endOut = e + tag.size() + 3;
        return xml.substr(open + 1, e - open - 1);
    }
    std::string Attribute(const std::string& xml, const std::string& tag, const std::string& attr)
    {
        size_t b = xml.find("<" + tag);
        if (b == std::string::npos) return std::string();
        size_t e = xml.find('>', b);
        std::string head = xml.substr(b, e - b);
        size_t a = head.find(attr + "=\"");
        if (a == std::string::npos) return std::string();
        a += attr.size() + 2;
        return head.substr(a, head.find('"', a) - a);
    }
    std::vector<int> Version(const std::string& path)
    {
        std::vector<int> v;
        size_t semi = path.find(';');
        std::string s = semi == std::string::npos ? path : path.substr(semi + 1);
        for (size_t p = 0; p < s.size();) {
            size_t d = s.find_first_of(".-", p);
            v.push_back(std::atoi(s.substr(p, d == std::string::npos ? std::string::npos : d - p).c_str()));
            if (d == std::string::npos) break;
            p = d + 1;
        }
        return v;
    }

    bool FileSha1(const std::string& path, std::string& hex)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in) return false;
        Sha1 s;
        std::vector<char> buf(1 << 20);
        while (in) {
            in.read(buf.data(), (std::streamsize)buf.size());
            if (in.gcount() > 0) s.Add(buf.data(), (size_t)in.gcount());
        }
        uint8_t d[20];
        s.Finish(d);
        static const char digits[] = "0123456789abcdef";
        hex.clear();
        for (uint8_t b : d) { hex += digits[b >> 4]; hex += digits[b & 15]; }
        return true;
    }
}

std::string SdkDirectory() { return Platform::UserConfigDirectory() + "/Android"; }

std::string NdkDirectory()
{
    Json j = ReadJson(InstalledFile());
    if (j.contains("packages") && j["packages"].is_array())
        for (auto& p : j["packages"])
            if (p.value("path", "").rfind("ndk;", 0) == 0) {
                std::string dir = SdkDirectory() + "/ndk/" + p.value("path", "").substr(4);
                std::error_code ec;
                if (fs::exists(dir, ec)) return dir;
            }
    return std::string();
}

std::string AdbPath()
{
    std::string adb = SdkDirectory() + "/platform-tools/adb" + (HostOs() == "windows" ? ".exe" : "");
    std::error_code ec;
    return fs::exists(adb, ec) ? adb : std::string();
}

std::vector<SdkLicense> InstalledLicenses()
{
    std::vector<SdkLicense> out;
    Json j = ReadJson(InstalledFile());
    if (!j.contains("packages") || !j["packages"].is_array()) return out;
    for (auto& p : j["packages"]) {
        std::string id = p.value("license", "");
        bool have = id.empty();
        for (auto& l : out) have = have || l.id == id;
        if (have) continue;
        SdkLicense l;
        l.id = id;
        Files::ReadAll(LicenseText(id), l.text);
        l.sha1 = Sha1Hex(l.text.data(), l.text.size());
        out.push_back(l);
    }
    return out;
}

bool Accepted(const SdkLicense& license)
{
    Json j = ReadJson(AcceptedFile());
    return !license.text.empty() && j.contains(license.id) && j[license.id].is_object() && j[license.id].value("sha1", "") == license.sha1;
}

bool AllAccepted(const std::vector<SdkLicense>& licenses)
{
    for (const SdkLicense& l : licenses) if (!Accepted(l)) return false;
    return true;
}

bool RecordAcceptance(const std::vector<SdkLicense>& licenses, std::string& error)
{
    std::error_code ec;
    fs::create_directories(SdkDirectory() + "/brick-licenses", ec);
    Json j = ReadJson(AcceptedFile());
    std::time_t now = std::time(nullptr);
    char when[32];
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    for (const SdkLicense& l : licenses) {
        if (!Files::WriteAtomic(LicenseText(l.id), l.text)) { error = "can't save the license text"; return false; }
        j[l.id] = { { "sha1", l.sha1 }, { "accepted", when } };
    }
    if (!WriteJson(AcceptedFile(), j)) { error = "can't write " + AcceptedFile(); return false; }
    return true;
}

// =============================================================================
//  Setup job
// =============================================================================
SdkSetup::~SdkSetup() { Join(); }
void SdkSetup::Join() { if (m_thread.joinable()) m_thread.join(); }
void SdkSetup::SetStatus(const std::string& s) { std::lock_guard<std::mutex> g(m_lock); m_status = s; }
std::string SdkSetup::Status() { std::lock_guard<std::mutex> g(m_lock); return m_status; }

// ---- downloading: curl where it's there (Linux, Windows 10 1803+ / 11). Windows without curl.exe (older Windows,
//      Wine / Proton) uses WinHTTP, which every Windows has - so the editor needs nothing installed for this.
#if defined(_WIN32)
static std::wstring WideOf(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static bool WinHttpDownload(const std::string& url, const std::string& path, std::string& error)
{
    std::wstring wurl = WideOf(url);
    URL_COMPONENTS uc {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = L"", urlPath[4096] = L"", extra[2048] = L"";
    uc.lpszHostName = host;    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = urlPath;  uc.dwUrlPathLength = 4096;
    uc.lpszExtraInfo = extra;  uc.dwExtraInfoLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { error = "not a web address: " + url; return false; }
    std::wstring object = std::wstring(urlPath) + extra;
    bool ok = false;
    HINTERNET session = WinHttpOpen(L"BrickEngine-Editor", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET connect = session ? WinHttpConnect(session, host, uc.nPort, 0) : nullptr;
    HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                     uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (session) WinHttpSetTimeouts(session, 30000, 30000, 60000, 60000);
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {                    // (redirects are followed by WinHTTP)
        DWORD status = 0, len = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX);
        if (status != 200) error = "the server answered " + std::to_string(status);
        else if (FILE* f = _wfopen(WideOf(path).c_str(), L"wb")) {
            std::vector<char> buf(1 << 16);
            ok = true;
            for (;;) {
                DWORD got = 0;
                if (!WinHttpReadData(request, buf.data(), (DWORD)buf.size(), &got)) { ok = false; error = "the download stopped (connection lost)"; break; }
                if (got == 0) break;                                    // done
                if (fwrite(buf.data(), 1, got, f) != got) { ok = false; error = "couldn't write " + path + " (disk full?)"; break; }
            }
            fclose(f);
        } else error = "couldn't create " + path;
    } else if (error.empty()) {
        error = "couldn't connect to " + url + " (Windows error " + std::to_string(GetLastError()) + ")";
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    if (session) WinHttpCloseHandle(session);
    return ok;
}
#endif

// url -> file. False + a message saying why.
static bool DownloadFile(const std::string& url, const std::string& path, std::string& error)
{
    error.clear();
    if (url.rfind("file://", 0) == 0) {                                 // a local copy (BRICK_ANDROID_REPOSITORY for testing)
        std::string from = url.substr(7);
#if defined(_WIN32)
        if (from.size() > 2 && from[0] == '/' && from[2] == ':') from.erase(0, 1);   // file:///C:/...
#endif
        if (Files::Copy(from, path, error)) return true;
        return false;
    }
    std::string curl = Platform::FindProgram("curl");
    if (!curl.empty()) {
        std::string out;
        if (Platform::RunCommand(Platform::QuoteArg(curl) + " -fsSL --retry 3 --connect-timeout 30 -o " + Platform::QuoteArg(path) + " " +
                                 Platform::QuoteArg(url), out) == 0) return true;
        error = Trim(out);
        return false;
    }
#if defined(_WIN32)
    for (int attempt = 0; attempt < 3; ++attempt) {                     // like curl --retry 3
        if (WinHttpDownload(url, path, error)) return true;
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    return false;
#else
    error = "curl isn't installed (Debian / Ubuntu: sudo apt install curl)";
    return false;
#endif
}

void SdkSetup::FetchPlan()
{
    if (m_state == State::Fetching || m_state == State::Installing) return;
    Join();
    m_state = State::Fetching;
    SetStatus("Reading Google's package list...");
    m_thread = std::thread([this] {
        std::string error;
        std::error_code ec;
        fs::create_directories(SdkDirectory(), ec);
        std::string xmlPath = SdkDirectory() + "/repository2-3.xml";
        if (!DownloadFile(Repository() + "repository2-3.xml", xmlPath, error)) {
            SetStatus("Couldn't download Google's package list (no internet, or dl.google.com is blocked): " + error);
            m_state = State::Failed;
            return;
        }
        std::string xml;
        Files::ReadAll(xmlPath, xml);
        // licenses
        std::vector<SdkLicense> all;
        for (size_t at = 0;;) {
            size_t b = xml.find("<license ", at);
            if (b == std::string::npos) break;
            size_t e = xml.find("</license>", b);
            if (e == std::string::npos) break;
            std::string chunk = xml.substr(b, e - b + 10);
            SdkLicense l;
            l.id = Attribute(chunk, "license", "id");
            l.text = Trim(Unescape(Inner(chunk, "license")));
            l.sha1 = Sha1Hex(l.text.data(), l.text.size());
            if (!l.id.empty() && !l.text.empty()) all.push_back(l);
            at = e + 10;
        }
        // packages: the newest stable NDK, and platform-tools (adb, to install games on a phone)
        SdkPackage ndk, tools;
        for (size_t at = 0;;) {
            size_t b = xml.find("<remotePackage ", at);
            if (b == std::string::npos) break;
            size_t e = xml.find("</remotePackage>", b);
            if (e == std::string::npos) break;
            std::string pkg = xml.substr(b, e - b);
            at = e + 16;
            std::string path = Attribute(pkg, "remotePackage", "path");
            if (Attribute(pkg, "channelRef", "ref") != "channel-0") continue;          // stable versions only
            bool isNdk = path.rfind("ndk;", 0) == 0, isTools = path == "platform-tools";
            if (!isNdk && !isTools) continue;
            SdkPackage p;
            p.path = path;
            p.name = Trim(Unescape(Inner(pkg, "display-name")));
            p.license = Attribute(pkg, "uses-license", "ref");
            for (size_t ap = 0;;) {                                                     // the archive for this OS
                size_t ae = 0;
                std::string archive = Inner(pkg, "archive", ap, &ae);
                if (ae == 0) break;
                ap = ae;
                std::string os = Trim(Inner(archive, "host-os"));
                if (!os.empty() && os != HostOs()) continue;
                std::string arch = Trim(Inner(archive, "host-arch"));
                if (!arch.empty() && arch != "x64" && arch != "x86_64") continue;
                std::string complete = Inner(archive, "complete");
                p.url = Trim(Inner(complete, "url"));
                p.sha1 = Trim(Inner(complete, "checksum"));
                p.size = std::strtoull(Trim(Inner(complete, "size")).c_str(), nullptr, 10);
                break;
            }
            if (p.url.empty()) continue;
            if (p.url.find("://") == std::string::npos) p.url = Repository() + p.url;
            if (isNdk && (ndk.path.empty() || Version(path) > Version(ndk.path))) ndk = p;
            if (isTools) tools = p;
        }
        if (ndk.path.empty()) { SetStatus("Google's package list has no NDK for this computer"); m_state = State::Failed; return; }
        packages.clear();
        licenses.clear();
        packages.push_back(ndk);
        if (!tools.path.empty()) packages.push_back(tools);
        for (const SdkPackage& p : packages) {
            bool have = false;
            for (auto& l : licenses) have = have || l.id == p.license;
            if (have) continue;
            for (auto& l : all) if (l.id == p.license) licenses.push_back(l);
            if (licenses.empty() || licenses.back().id != p.license) {
                SetStatus("the license '" + p.license + "' of " + p.path + " isn't in the package list");
                m_state = State::Failed;
                return;
            }
        }
        uint64_t total = 0;
        for (auto& p : packages) total += p.size;
        SetStatus("Ready to download " + std::to_string(total / (1024 * 1024)) + " MB once the license is accepted.");
        m_state = State::NeedsLicense;
    });
}

void SdkSetup::Install()
{
    if (m_state != State::NeedsLicense) return;
    if (!AllAccepted(licenses)) { SetStatus("The license hasn't been accepted."); return; }   // never without it
    Join();
    m_state = State::Installing;
    m_progress = 0.0f;
    m_thread = std::thread([this] {
        std::string err;
        uint64_t total = 0, done = 0;
        for (auto& p : packages) total += p.size ? p.size : 1;
        Json installed = ReadJson(InstalledFile());
        if (!installed.contains("packages") || !installed["packages"].is_array()) installed["packages"] = Json::array();
        for (const SdkPackage& p : packages) {
            std::string zip = SdkDirectory() + "/download.zip";
            SetStatus("Downloading " + p.name + " (" + std::to_string(p.size / (1024 * 1024)) + " MB)...");
            std::error_code ec;
            fs::remove(zip, ec);
            // downloading in the background of this job; the size of the file so far is the progress
            std::atomic<bool> running { true };
            std::thread watch([&] {
                while (running) {
                    std::error_code e2;
                    uint64_t have = fs::exists(zip, e2) ? fs::file_size(zip, e2) : 0;
                    m_progress = (float)((double)(done + have * 0.8) / (double)total);
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                }
            });
            bool downloaded = DownloadFile(p.url, zip, err);
            running = false;
            watch.join();
            if (!downloaded) { SetStatus("Download failed: " + p.url + " - " + err); m_state = State::Failed; return; }
            SetStatus("Checking " + p.name + "...");
            std::string sha;
            if (!p.sha1.empty() && (!FileSha1(zip, sha) || sha != p.sha1)) {
                SetStatus("The download of " + p.name + " is damaged (checksum differs) - try again");
                fs::remove(zip, ec);
                m_state = State::Failed;
                return;
            }
            // Google's zips hold one top folder (android-ndk-r27c/, platform-tools/): unpack, then move it to its place
            SetStatus("Unpacking " + p.name + "...");
            std::string tmp = SdkDirectory() + "/unpack";
            fs::remove_all(tmp, ec);
            std::atomic<float> unzipProgress { 0.0f };
            std::atomic<bool> unzipping { true };
            std::thread watch2([&] {
                while (unzipping) { m_progress = (float)((done + p.size * (0.8 + 0.2 * unzipProgress)) / (double)total); std::this_thread::sleep_for(std::chrono::milliseconds(250)); }
            });
            bool ok = Unzip(zip, tmp, err, &unzipProgress);
            unzipping = false;
            watch2.join();
            fs::remove(zip, ec);
            if (!ok) { SetStatus("Couldn't unpack " + p.name + ": " + err); m_state = State::Failed; return; }
            std::string top;
            for (auto& e : fs::directory_iterator(tmp, ec)) if (e.is_directory(ec)) { top = e.path().string(); break; }
            std::string dest = p.path.rfind("ndk;", 0) == 0 ? SdkDirectory() + "/ndk/" + p.path.substr(4) : SdkDirectory() + "/" + p.path;
            fs::remove_all(dest, ec);
            fs::create_directories(fs::path(dest).parent_path(), ec);
            fs::rename(top.empty() ? tmp : top, dest, ec);
            if (ec) { SetStatus("Couldn't move " + p.name + " into place: " + ec.message()); m_state = State::Failed; return; }
            fs::remove_all(tmp, ec);
            Json entry = { { "path", p.path }, { "license", p.license }, { "url", p.url }, { "sha1", p.sha1 } };
            Json kept = Json::array();
            for (auto& q : installed["packages"])                     // an older NDK entry is replaced
                if (!(q.value("path", "") == p.path || (p.path.rfind("ndk;", 0) == 0 && q.value("path", "").rfind("ndk;", 0) == 0))) kept.push_back(q);
            kept.push_back(entry);
            installed["packages"] = kept;
            WriteJson(InstalledFile(), installed);
            done += p.size ? p.size : 1;
            m_progress = (float)((double)done / (double)total);
        }
        SetStatus("Android NDK installed: " + NdkDirectory());
        m_state = State::Done;
    });
}

// =============================================================================
//  Unzip
// =============================================================================
namespace {
    uint32_t U16(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
    uint32_t U32(const uint8_t* p) { return U16(p) | U16(p + 2) << 16; }
    uint64_t U64(const uint8_t* p) { return (uint64_t)U32(p) | (uint64_t)U32(p + 4) << 32; }
}

bool Unzip(const std::string& zipPath, const std::string& folder, std::string& error, std::atomic<float>* progress, bool allowLinks)
{
    std::ifstream in(zipPath, std::ios::binary);
    if (!in) { error = "can't open " + zipPath; return false; }
    in.seekg(0, std::ios::end);
    const uint64_t size = (uint64_t)in.tellg();
    auto readAt = [&](uint64_t at, size_t n, std::vector<uint8_t>& buf) {
        buf.resize(n);
        in.clear();
        in.seekg((std::streamoff)at);
        in.read((char*)buf.data(), (std::streamsize)n);
        return (size_t)in.gcount() == n;
    };
    // the end record, in the last 64 KB
    std::vector<uint8_t> tail;
    uint64_t tailStart = size > 65557 ? size - 65557 : 0;
    if (size < 22 || !readAt(tailStart, (size_t)(size - tailStart), tail)) { error = "not a zip file"; return false; }
    size_t e = std::string::npos;
    for (size_t i = tail.size() - 22 + 1; i-- > 0;) if (U32(&tail[i]) == 0x06054b50) { e = i; break; }
    if (e == std::string::npos) { error = "not a zip file"; return false; }
    uint64_t count = U16(&tail[e + 10]), cdSize = U32(&tail[e + 12]), cd = U32(&tail[e + 16]);
    if (e >= 20 && U32(&tail[e - 20]) == 0x07064b50) {                     // zip64
        std::vector<uint8_t> z;
        if (!readAt(U64(&tail[e - 20 + 8]), 56, z) || U32(z.data()) != 0x06064b50) { error = "damaged zip64 record"; return false; }
        count = U64(&z[32]); cdSize = U64(&z[40]); cd = U64(&z[48]);
    }
    std::vector<uint8_t> dir;
    if (cd + cdSize > size || !readAt(cd, (size_t)cdSize, dir)) { error = "damaged zip directory"; return false; }
    const fs::path root = fs::absolute(folder);
    std::error_code ec;
    fs::create_directories(root, ec);
    uint64_t doneBytes = 0;
    size_t at = 0;
    std::vector<uint8_t> local, data;
    for (uint64_t i = 0; i < count; ++i) {
        if (at + 46 > dir.size() || U32(&dir[at]) != 0x02014b50) { error = "damaged zip directory"; return false; }
        const uint8_t* c = &dir[at];
        uint32_t madeBy = U16(c + 4) >> 8, method = U16(c + 10), nameLen = U16(c + 28), extraLen = U16(c + 30), commentLen = U16(c + 32);
        uint64_t csize = U32(c + 20), usize = U32(c + 24), offset = U32(c + 42);
        uint32_t attrs = U32(c + 38);
        if (at + 46 + nameLen + extraLen > dir.size()) { error = "damaged zip directory"; return false; }
        std::string name((const char*)c + 46, nameLen);
        for (size_t x = 0; x + 4 <= extraLen;) {                          // zip64 sizes / offset
            const uint8_t* f = c + 46 + nameLen + x;
            uint32_t id = U16(f), len = U16(f + 2);
            if (id == 0x0001) {
                size_t k = 4;
                if (usize == 0xFFFFFFFFu && k + 8 <= 4 + len) { usize = U64(f + k); k += 8; }
                if (csize == 0xFFFFFFFFu && k + 8 <= 4 + len) { csize = U64(f + k); k += 8; }
                if (offset == 0xFFFFFFFFu && k + 8 <= 4 + len) { offset = U64(f + k); k += 8; }
            }
            x += 4 + len;
        }
        at += 46 + nameLen + extraLen + commentLen;
        // never outside the folder ("zip slip")
        fs::path rel = fs::path(name).lexically_normal();
        if (name.empty() || rel.is_absolute() || name[0] == '/' || name.find(':') != std::string::npos ||
            (!rel.empty() && *rel.begin() == "..")) { error = "unsafe path in the zip: " + name; return false; }
        fs::path out = root / rel;
        if (name.back() == '/') { fs::create_directories(out, ec); continue; }
        if (!readAt(offset, 30, local) || U32(local.data()) != 0x04034b50) { error = "damaged zip entry " + name; return false; }
        uint64_t dataAt = offset + 30 + U16(&local[26]) + U16(&local[28]);
        if (dataAt + csize > size || csize > ((uint64_t)1 << 31) || !readAt(dataAt, (size_t)csize, data)) { error = "damaged zip entry " + name; return false; }
        std::string content;
        if (method == 0) content.assign((const char*)data.data(), data.size());
        else if (method == 8) {
            int len = 0;
            char* raw = stbi_zlib_decode_noheader_malloc((const char*)data.data(), (int)data.size(), &len);
            if (!raw || (uint64_t)len != usize) { std::free(raw); error = "can't unpack " + name; return false; }
            content.assign(raw, (size_t)len);
            std::free(raw);
        } else { error = name + " uses an unknown compression"; return false; }
        fs::create_directories(out.parent_path(), ec);
        uint32_t mode = madeBy == 3 ? attrs >> 16 : 0;
        if ((mode & 0170000) == 0120000) {                                // a symlink: its target is the content
            if (!allowLinks) { error = "the zip holds a link (" + name + "), which isn't allowed here"; return false; }
#if !defined(_WIN32)
            fs::remove(out, ec);
            fs::create_symlink(content, out, ec);
            if (ec) { error = "can't make the link " + name + ": " + ec.message(); return false; }
#endif
        } else {
            std::ofstream f(out, std::ios::binary | std::ios::trunc);
            f.write(content.data(), (std::streamsize)content.size());
            if (!f) { error = "can't write " + out.string(); return false; }
            f.close();
#if !defined(_WIN32)
            if (mode & 0111) fs::permissions(out, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
#endif
        }
        doneBytes += csize;
        if (progress) *progress = size ? (float)((double)doneBytes / (double)size) : 1.0f;
    }
    return true;
}

} // namespace Android
} // namespace BE
