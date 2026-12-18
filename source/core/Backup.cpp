#include "core/Backup.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "apps/MemoStore.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

namespace backup {

namespace {
bool endsWith(const std::string& s, const char* suf)
{
    const size_t n = strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

// Data files, relative to the data folder.
std::vector<std::string> dataFiles(const std::string& base)
{
    std::vector<std::string> out;
    for (const std::string& n : storage::listDir(base))
        if (endsWith(n, ".json") || endsWith(n, ".vault")) out.push_back(n);   // .vault: Passwords, 2FA Codes
    for (const std::string& n : storage::listDir(base + "/scribbles"))
        if (endsWith(n, ".bin")) out.push_back("scribbles/" + n);
    for (const std::string& n : storage::listDir(base + "/memos"))
        if (endsWith(n, ".wav") || endsWith(n, ".opus")) out.push_back("memos/" + n);   // not .part/.tmp
    for (const std::string& n : storage::listDir(base + "/games"))   // saved games and their statistics
        if (endsWith(n, ".json")) out.push_back("games/" + n);
    return out;
}

// Voice memos can be many megabytes: copied in pieces, straight to the card
// (after the queued writes, so a queued removal can't land afterwards).
bool copyLarge(const std::string& from, const std::string& to)
{
    storage::flush();
    FILE* in = fopen(from.c_str(), "rb");
    if (!in) return false;
    const std::string tmp = to + ".tmp";
    FILE* out = fopen(tmp.c_str(), "wb");
    if (!out) { fclose(in); return false; }
    static char buf[32 * 1024];
    bool ok = true;
    size_t n;
    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0) ok = fwrite(buf, 1, n, out) == n;
    ok = !ferror(in) && ok;
    fclose(in);
    ok = (fclose(out) == 0) && ok;
    if (ok) {
        ::remove(to.c_str());
        ok = rename(tmp.c_str(), to.c_str()) == 0;
    }
    if (!ok) ::remove(tmp.c_str());
    return ok;
}

// Waits for the write, so progress is real and only one file is held in memory.
bool copy(const std::string& from, const std::string& to)
{
    if (endsWith(from, ".wav") || endsWith(from, ".opus")) return copyLarge(from, to);
    std::vector<unsigned char> bytes;
    if (!storage::readBytes(from, bytes) || !storage::writeBytesAtomic(to, bytes.data(), bytes.size())) return false;
    storage::flush();
    return true;
}
} // namespace

std::string create(int* fileCount, const char* suffix, const Progress& progress)
{
    const LocalTime t = rtc::now();
    char name[48];
    snprintf(name, sizeof name, "%04d-%02d-%02d_%02d%02d%02d%s", t.year, t.month + 1, t.day, t.hour, t.minute,
             t.second, suffix);
    const std::string dir = storage::path("backups/" + std::string(name));
    storage::makeDir(storage::path("backups"));
    if (!storage::makeDir(dir)) return "";
    storage::makeDir(dir + "/scribbles");
    storage::makeDir(dir + "/memos");
    storage::makeDir(dir + "/games");

    int n = 0;
    memos::CompressHold hold;   // no memo swaps its .wav for a .opus mid-copy
    const std::vector<std::string> files = dataFiles(storage::path("").substr(0, storage::path("").size() - 1));
    for (const std::string& f : files) {
        if (!copy(storage::path(f), dir + "/" + f)) return "";
        progress.step(++n, (int)files.size());
    }
    if (fileCount) *fileCount = n;
    return name;
}

std::vector<std::string> files()
{
    return dataFiles(storage::path("").substr(0, storage::path("").size() - 1));
}

std::vector<std::string> list()
{
    std::vector<std::string> names;
    for (const std::string& n : storage::listDir(storage::path("backups")))
        if (n.size() >= 15 && n[4] == '-') names.push_back(n);
    std::sort(names.rbegin(), names.rend());
    return names;
}

bool restore(const std::string& name, int* fileCount, const Progress& progress)
{
    const std::string src = storage::path("backups/" + name);
    const std::vector<std::string> files = dataFiles(src);
    if (files.empty()) return false;
    memos::stopCompressing();   // the memos are about to be replaced
    // Progress: the safety backup is the first half, restoring the second.
    if (create(nullptr, "-before-restore", progress.part(0.0f, 0.5f)).empty()) return false;
    const Progress restoring = progress.part(0.5f, 1.0f);
    storage::makeDir(storage::path("memos"));
    storage::makeDir(storage::path("games"));

    // Remove current data files so nothing newer lingers next to the old set.
    const std::string root = storage::path("").substr(0, storage::path("").size() - 1);
    for (const std::string& f : dataFiles(root)) storage::removeFile(storage::path(f));

    int n = 0;
    bool ok = true;
    for (size_t i = 0; i < files.size(); i++) {
        if (copy(src + "/" + files[i], storage::path(files[i]))) n++;
        else ok = false;
        restoring.step((int)i + 1, (int)files.size());
    }
    if (fileCount) *fileCount = n;
    return ok;
}

std::string describe(const std::string& name)
{
    int y, mo, d, h, mi, s = 0;
    if (sscanf(name.c_str(), "%4d-%2d-%2d_%2d%2d%2d", &y, &mo, &d, &h, &mi, &s) < 5) return name;
    char hm[16];
    rtc::formatHM(hm, sizeof hm, h, mi, settings().use24h);
    std::string out = date::monthDayYear(y, mo, d) + " at " + hm;
    if (name.find("before-restore") != std::string::npos) out += " (auto)";
    return out;
}

} // namespace backup
