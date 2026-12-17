#include "core/PrivateStore.hpp"

#include <cstring>
#include <vector>

#include "core/Crypto.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

namespace secure {

namespace {
const char kMagic[4] = {'P', 'K', 'E', '1'};
}

bool isEncryptedFile(const std::string& name)
{
    std::vector<unsigned char> bytes;
    return storage::readBytes(storage::path(name), bytes) && bytes.size() >= 4 && memcmp(bytes.data(), kMagic, 4) == 0;
}

Read read(const std::string& name, std::string& out)
{
    out.clear();
    std::vector<unsigned char> bytes;
    if (!storage::exists(storage::path(name))) return Read::Missing;
    if (!storage::readBytes(storage::path(name), bytes)) return Read::Corrupt;
    if (bytes.size() >= 4 && memcmp(bytes.data(), kMagic, 4) == 0) {
        if (!crypto::hasDataKey()) return Read::Locked;
        return crypto::open(crypto::dataKey(), bytes.data() + 4, bytes.size() - 4, out) ? Read::Ok : Read::Corrupt;
    }
    out.assign((const char*)bytes.data(), bytes.size());
    return Read::Ok;
}

bool write(const std::string& name, const std::string& data)
{
    if (!settings().encryptData) return storage::writeTextAtomic(storage::path(name), data);
    if (!crypto::hasDataKey()) return false;
    std::vector<uint8_t> sealed = crypto::seal(crypto::dataKey(), data);
    if (sealed.empty()) return false;
    std::vector<uint8_t> file(kMagic, kMagic + 4);
    file.insert(file.end(), sealed.begin(), sealed.end());
    return storage::writeBytesAtomic(storage::path(name), file.data(), file.size());
}

} // namespace secure
