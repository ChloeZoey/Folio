#pragma once
// SD card file access. All PocketOS data lives under sdmc:/3ds/PocketOS/.
//
// Writes are atomic: data goes to "<file>.tmp" first and only replaces the
// real file once fully written, so a crash or dead battery mid-save can't
// leave a half-written file behind.

#include <string>
#include <vector>

namespace storage {

bool init();                                   // creates the data folders
std::string path(const std::string& name);    // "notes/1.json" -> full SD path

bool readText(const std::string& fullPath, std::string& out);
bool writeTextAtomic(const std::string& fullPath, const std::string& data);
bool readBytes(const std::string& fullPath, std::vector<unsigned char>& out);
bool writeBytesAtomic(const std::string& fullPath, const void* data, size_t size);

bool exists(const std::string& fullPath);
bool removeFile(const std::string& fullPath);
bool makeDir(const std::string& fullPath);
std::vector<std::string> listDir(const std::string& fullPath);   // file names only

} // namespace storage
