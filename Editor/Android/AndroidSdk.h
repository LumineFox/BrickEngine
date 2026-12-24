// =============================================================================
//  AndroidSdk.h  -  getting Google's Android NDK (the compiler for Android) and keeping track of the
//  user's acceptance of its license.
//
//  Nothing is downloaded until the user has read and accepted the license of every package, and the
//  Build window shows the license again (and stops) if this user hasn't accepted it on this computer -
//  even when the NDK is already there. The engine never accepts a license on anyone's behalf.
//
//  Files (in the user's config folder, never in a project):
//      Android/                          the engine's own Android SDK folder (Google's layout: ndk/<version>, platform-tools)
//      Android/brick-licenses/<id>.txt   the text of each license the packages use (to show it again later)
//      Android/brick-accepted.json       which license texts this user accepted, and when (SHA-1 of each text)
//      Android/brick-installed.json      what was installed, from which archive, under which license
//
//  Downloads go through curl (Linux: installed almost everywhere; Windows 10+: built in), straight from
//  Google (dl.google.com/android/repository) - the engine's own download never contains Google's files.
// =============================================================================
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace BE {
namespace Android {

struct SdkLicense { std::string id, text, sha1; };
struct SdkPackage {
    std::string path;            // "ndk;27.2.12479018", "platform-tools"
    std::string name;            // "NDK (Side by side) 27.2.12479018"
    std::string license;         // its license id
    std::string url, sha1;       // the archive for this computer's OS
    uint64_t size = 0;
};

std::string SdkDirectory();                       // <config>/Android
std::string NdkDirectory();                       // the installed NDK, "" if none
std::string AdbPath();                            // platform-tools/adb, "" if not installed

// ---- licenses ----
// The licenses the installed packages use, with their saved text
std::vector<SdkLicense> InstalledLicenses();
// True if this user accepted exactly these texts (a changed license text has to be accepted again)
bool Accepted(const SdkLicense& license);
bool AllAccepted(const std::vector<SdkLicense>& licenses);
// Remembers that the user accepted these (called only from the license page, after the user ticked it)
bool RecordAcceptance(const std::vector<SdkLicense>& licenses, std::string& error);

// ---- setting up (a background job the Build window shows) ----
class SdkSetup {
public:
    enum class State { Idle, Fetching, NeedsLicense, Installing, Done, Failed };
    ~SdkSetup();
    void FetchPlan();                              // reads Google's package list: what to download, and its licenses
    void Install();                                // only after RecordAcceptance for every license of the plan
    State state() const { return m_state; }
    std::string Status();                          // what it's doing / why it failed
    float Progress() const { return m_progress; }  // 0..1 while installing
    std::vector<SdkLicense> licenses;              // the plan (valid in NeedsLicense)
    std::vector<SdkPackage> packages;
private:
    void SetStatus(const std::string& s);
    void Join();
    std::thread m_thread;
    std::atomic<State> m_state { State::Idle };
    std::atomic<float> m_progress { 0.0f };
    std::mutex m_lock;
    std::string m_status;
};

// ---- zip files (Google's packages, Android's APKs) ----
// Unpacks a zip (zip64 too) into a folder, keeping Unix file modes and symlinks. progress: 0..1
bool Unzip(const std::string& zipPath, const std::string& folder, std::string& error, std::atomic<float>* progress = nullptr,
           bool allowLinks = true);

} // namespace Android
} // namespace BE
