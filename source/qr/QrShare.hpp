#pragma once
// Showing something as a QR code on the top screen, for a phone's camera:
// "Share… > Show as QR code" in Contacts, Calendar, Notes, Lists and To-Do, "Make a
// QR code" in the QR Scanner, and 2FA Codes' "Export to phone (QR)".
//
// The code is drawn black on white (in the dark theme too) with a quiet zone
// of 4 modules, a whole number of pixels a module, centred, with the 3D off
// and the screens at full brightness (Scene::showsCodeToScan). Codes too
// dense to read off the screen (past version 23, see qrfmt) are not shown:
// show() offers a shorter form if the item has one, else says it's too long.

#include <functional>
#include <string>
#include <utility>
#include <vector>

class App;
struct Input;
struct Contact;
struct Event;
struct Note;
struct Task;
struct CheckList;
class Gfx;

namespace qrshare {

// A code as a texture: one texel a module, a white quiet zone of 4 modules,
// drawn at a whole number of pixels a module. Wiped when changed or destroyed.
class CodeImage {
public:
    CodeImage();
    ~CodeImage();
    CodeImage(const CodeImage&) = delete;
    CodeImage& operator=(const CodeImage&) = delete;
    // Encodes text (wiping the encoder's buffers); false if it doesn't fit
    // (qrfmt::encodeForScreen) or there's no memory.
    bool set(const std::string& text, int maxVersion = 23);
    void clear();
    bool ready() const { return modules_ > 0; }
    int modules() const { return modules_; }   // a side, quiet zone included
    int version() const { return version_; }
    bool lowEcc() const { return lowEcc_; }
    void draw(Gfx& g, float x, float y, int pixelsPerModule) const;

private:
    struct Tex;
    Tex* t_;
    int modules_ = 0, version_ = 0;
    bool lowEcc_ = false;
};

struct ShareItem {
    std::string kind;    // "Contact", "Event", "Note"... (the bottom screen's heading)
    std::string title;
    std::string text;    // what the code holds
    // Shorter forms, in order, for when text is too long: {"the notes", text}
    // means "leave out the notes".
    std::vector<std::pair<std::string, std::string>> shorter;
    // A secret (2FA Codes): hidden until tapped, hides itself after 60 s,
    // and closes when guard says so (the app's lock).
    bool secret = false;
    std::function<bool(const Input&)> guard;
    void wipe();
};

// Takes the item; its text is wiped when the code closes.
void show(App& app, ShareItem item);

ShareItem fromContact(const Contact& c);
ShareItem fromEvent(const Event& e);
ShareItem fromNote(const Note& n);
ShareItem fromTask(const Task& t);
ShareItem fromList(const CheckList& l);

} // namespace qrshare
