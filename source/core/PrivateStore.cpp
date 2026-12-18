#include "core/PrivateStore.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

#include "core/Crypto.hpp"
#include "core/SecureMem.hpp"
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

Read read(const std::string& name, std::string& out, const std::vector<uint8_t>& key)
{
    secmem::wipe(out);
    std::vector<unsigned char> bytes;
    if (!storage::exists(storage::path(name))) return Read::Missing;
    if (!storage::readBytes(storage::path(name), bytes)) return Read::Corrupt;
    if (bytes.size() >= 4 && memcmp(bytes.data(), kMagic, 4) == 0) {
        if (key.size() != 32) return Read::Locked;
        return crypto::open(key, bytes.data() + 4, bytes.size() - 4, out) ? Read::Ok : Read::Corrupt;
    }
    out.assign((const char*)bytes.data(), bytes.size());
    return Read::Ok;
}

Read read(const std::string& name, std::string& out)
{
    static const std::vector<uint8_t> kNone;
    return read(name, out, crypto::hasDataKey() ? crypto::dataKey() : kNone);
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

bool writeLater(const std::string& name, std::function<bool(std::string& text)> make)
{
    const bool encrypt = settings().encryptData;
    if (encrypt && !crypto::hasDataKey()) return false;
    std::vector<uint8_t> key;
    if (encrypt) key = crypto::dataKey();
    return storage::writeLater(storage::path(name), [make = std::move(make), key = std::move(key), encrypt](
                                                        std::vector<unsigned char>& out) mutable {
        // The text is wiped as soon as it is written or sealed (for a vault
        // it is already sealed with the app's key; for other files it may be
        // plain personal data).
        SecureString text;
        if (!make(text)) return false;
        if (!encrypt) {
            out.assign(text.begin(), text.end());
            return true;
        }
        std::vector<uint8_t> sealed = crypto::seal(key, text);
        secmem::wipe(key);
        text.wipe();
        if (sealed.empty()) return false;
        out.reserve(4 + sealed.size());
        out.assign(kMagic, kMagic + 4);
        out.insert(out.end(), sealed.begin(), sealed.end());
        return true;
    });
}

} // namespace secure
