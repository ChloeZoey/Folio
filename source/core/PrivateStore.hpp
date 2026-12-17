#pragma once
// Personal data files (tasks, contacts, notes, events, scribbles). Written
// encrypted when Settings::encryptData is on, plain otherwise. Reading
// accepts either, so turning encryption on or off can convert file by file.

#include <functional>
#include <cstdint>
#include <string>
#include <vector>

namespace secure {

enum class Read { Ok, Missing, Locked, Corrupt };

// name is relative to the data folder ("todos.json", "scribbles/3.bin").
Read read(const std::string& name, std::string& out);
// The same with a given key (empty: none) instead of the current one.
Read read(const std::string& name, std::string& out, const std::vector<uint8_t>& key);
// Refuses (returns false) when encryption is on but no key is loaded, so
// plaintext is never written by mistake.
bool write(const std::string& name, const std::string& data);
bool isEncryptedFile(const std::string& name);

// Like write, but the text is made (and encrypted) on the storage worker
// thread (see storage::writeLater), so saving a big store doesn't freeze the
// screen. `make` must only use what it captured, never live app data. The
// encryption setting and key are taken now. Returns false if it was refused.
bool writeLater(const std::string& name, std::function<bool(std::string& text)> make);

} // namespace secure
