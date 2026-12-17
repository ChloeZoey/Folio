#include "core/Backup.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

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
        if (endsWith(n, ".json")) out.push_back(n);
    for (const std::string& n : storage::listDir(base + "/scribbles"))
        if (endsWith(n, ".bin")) out.push_back("scribbles/" + n);
    return out;
}

bool copy(const std::string& from, const std::string& to)
{
    std::vector<unsigned char> bytes;
    return storage::readBytes(from, bytes) && storage::writeBytesAtomic(to, bytes.data(), bytes.size());
}
} // namespace

std::string create(int* fileCount, const char* suffix)
{
    const LocalTime t = rtc::now();
    char name[48];
    snprintf(name, sizeof name, "%04d-%02d-%02d_%02d%02d%02d%s", t.year, t.month + 1, t.day, t.hour, t.minute,
             t.second, suffix);
    const std::string dir = storage::path("backups/" + std::string(name));
    storage::makeDir(storage::path("backups"));
    if (!storage::makeDir(dir)) return "";
    storage::makeDir(dir + "/scribbles");

    int n = 0;
    for (const std::string& f : dataFiles(storage::path("").substr(0, storage::path("").size() - 1))) {
        if (!copy(storage::path(f), dir + "/" + f)) return "";
        n++;
    }
    if (fileCount) *fileCount = n;
    return name;
}

std::vector<std::string> list()
{
    std::vector<std::string> names;
    for (const std::string& n : storage::listDir(storage::path("backups")))
        if (n.size() >= 15 && n[4] == '-') names.push_back(n);
    std::sort(names.rbegin(), names.rend());
    return names;
}

bool restore(const std::string& name, int* fileCount)
{
    const std::string src = storage::path("backups/" + name);
    const std::vector<std::string> files = dataFiles(src);
    if (files.empty()) return false;
    if (create(nullptr, "-before-restore").empty()) return false;

    // Remove current data files so nothing newer lingers next to the old set.
    const std::string root = storage::path("").substr(0, storage::path("").size() - 1);
    for (const std::string& f : dataFiles(root)) storage::removeFile(storage::path(f));

    int n = 0;
    bool ok = true;
    for (const std::string& f : files) {
        if (copy(src + "/" + f, storage::path(f))) n++;
        else ok = false;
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
    std::string out = date::monthShort(mo) + std::string(" ") + std::to_string(d) + ", " + std::to_string(y) + " at " + hm;
    if (name.find("before-restore") != std::string::npos) out += " (auto)";
    return out;
}

} // namespace backup
