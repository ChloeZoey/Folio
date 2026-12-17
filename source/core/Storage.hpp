#pragma once
// SD card file access. All Folio data lives under sdmc:/3ds/Folio/.
//
// Writes are atomic: data goes to "<file>.tmp" first and only replaces the
// real file once fully written, so a crash or dead battery mid-save can't
// leave a half-written file behind.
//
// Writes and removals happen in the background (SD access is slow on the
// console and would freeze the UI): they return at once and are carried out
// in order by a worker thread. Reads and exists() see pending changes, so
// callers can't tell the difference. flush() waits until everything is on
// the card (before backups, exit, sleep and the HOME menu).

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace storage {

// A file read done by the worker thread, after any writes queued before it,
// so opening a screen never waits on the card. Poll ready() each frame.
class AsyncRead {
public:
    bool ready() const { return __atomic_load_n(&ready_, __ATOMIC_ACQUIRE); }
    bool ok() const { return ok_; }                                   // after ready()
    const std::vector<unsigned char>& data() const { return data_; }  // after ready()
    std::string text() const { return std::string(data_.begin(), data_.end()); }
    void wait() const;   // blocks until ready (e.g. when a scene closes before it arrives)

    bool ready_ = false;   // written by the worker
    bool ok_ = false;
    std::vector<unsigned char> data_;
};
std::shared_ptr<AsyncRead> readAsync(const std::string& fullPath);

bool init();                                   // creates the data folders, starts the writer
void shutdown();                               // flushes and stops the writer
void flush();                                  // waits for pending writes
bool flushFor(int ms);                         // the same, but gives up after `ms`; true if done

// A tiny diagnostic log written straight to sdmc:/3ds/Folio/trace.txt
// (not through the worker), for finding where a hang happens: the last line
// survives a forced power-off.
void trace(const char* event);
std::string path(const std::string& name);    // "notes/1.json" -> full SD path

bool readText(const std::string& fullPath, std::string& out);
bool writeTextAtomic(const std::string& fullPath, const std::string& data);
bool readBytes(const std::string& fullPath, std::vector<unsigned char>& out);
bool writeBytesAtomic(const std::string& fullPath, const void* data, size_t size);

// Like writeBytesAtomic, but the bytes are made by `make` on the worker
// thread, so slow encoding (building a big JSON file, encrypting it) never
// holds up the UI. `make` must only use what it captured (a snapshot of the
// data), never live app state; returning false writes nothing. A later save
// of the same file replaces this one if it hasn't started yet. Reading the
// file before it is written waits for it.
using Producer = std::function<bool(std::vector<unsigned char>& out)>;
bool writeLater(const std::string& fullPath, Producer make);

// Debug builds (the /stress screenshot flag): drop every write and removal,
// so generated data never reaches the card.
void setReadOnly(bool on);

bool exists(const std::string& fullPath);
bool removeFile(const std::string& fullPath);   // background; true if queued
bool makeDir(const std::string& fullPath);
std::vector<std::string> listDir(const std::string& fullPath);   // file names only (flushes first)

} // namespace storage
