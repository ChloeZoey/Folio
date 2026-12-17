#pragma once
// Personal data files (tasks, contacts, notes, events, scribbles). Written
// encrypted when Settings::encryptData is on, plain otherwise. Reading
// accepts either, so turning encryption on or off can convert file by file.

#include <string>

namespace secure {

enum class Read { Ok, Missing, Locked, Corrupt };

// name is relative to the data folder ("todos.json", "scribbles/3.bin").
Read read(const std::string& name, std::string& out);
// Refuses (returns false) when encryption is on but no key is loaded, so
// plaintext is never written by mistake.
bool write(const std::string& name, const std::string& data);
bool isEncryptedFile(const std::string& name);

} // namespace secure
