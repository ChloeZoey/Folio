#include "core/Storage.hpp"

#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>

namespace {
const char* const kRoot = "sdmc:/3ds/PocketOS";

// If a save was interrupted after the old file was removed but before the
// temp file was renamed, the temp file is complete: finish the job.
void recover(const std::string& p)
{
    std::string tmp = p + ".tmp";
    if (!storage::exists(p) && storage::exists(tmp)) rename(tmp.c_str(), p.c_str());
}
} // namespace

namespace storage {

bool init()
{
    makeDir("sdmc:/3ds");
    bool ok = makeDir(kRoot);
    makeDir(path("notes"));
    makeDir(path("scribbles"));
    return ok;
}

std::string path(const std::string& name)
{
    return std::string(kRoot) + "/" + name;
}

bool exists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

bool removeFile(const std::string& p) { return ::remove(p.c_str()) == 0; }

bool makeDir(const std::string& p)
{
    if (exists(p)) return true;
    return mkdir(p.c_str(), 0777) == 0;
}

std::vector<std::string> listDir(const std::string& p)
{
    std::vector<std::string> names;
    DIR* dir = opendir(p.c_str());
    if (!dir) return names;
    while (struct dirent* e = readdir(dir)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
    }
    closedir(dir);
    return names;
}

bool readBytes(const std::string& p, std::vector<unsigned char>& out)
{
    recover(p);
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) { fclose(f); return false; }
    out.resize((size_t)size);
    size_t got = size ? fread(out.data(), 1, (size_t)size, f) : 0;
    fclose(f);
    return got == (size_t)size;
}

bool readText(const std::string& p, std::string& out)
{
    std::vector<unsigned char> bytes;
    if (!readBytes(p, bytes)) return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}

bool writeBytesAtomic(const std::string& p, const void* data, size_t size)
{
    std::string tmp = p + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = (fflush(f) == 0) && ok;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { ::remove(tmp.c_str()); return false; }

    // The 3DS SD driver won't rename over an existing file, so remove first.
    ::remove(p.c_str());
    return rename(tmp.c_str(), p.c_str()) == 0;
}

bool writeTextAtomic(const std::string& p, const std::string& data)
{
    return writeBytesAtomic(p, data.data(), data.size());
}

} // namespace storage
