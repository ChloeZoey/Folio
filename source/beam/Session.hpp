#pragma once
// One Beam session on a worker thread (3DS only): the transport (local
// wireless, or the IR port in Folio or Palm mode) and its protocol state
// machine (FolioLink or PalmBeam) both live on the worker, so the screen
// never waits on the radio. The main thread reads a status snapshot, takes
// complete incoming items (already parsed and sanitized, but not stored:
// the stores aren't thread-safe, so the screen adds them) and passes the
// user's Accept / Decline back.
//
// Like Transfer, it runs only while its screen is open, and stops by itself
// on the HOME menu, sleep and exit (an APT hook).

#include <3ds.h>
#include <atomic>
#include <deque>
#include <string>
#include <vector>

#include "beam/Item.hpp"

namespace beam {

enum class Transport { Wireless, Infrared, Palm };

struct Incoming {
    std::vector<Item> items;   // one from Folio; a Palm object may hold several
    std::string from;
    bool fromPalm = false;
    int unreadable = 0;        // a bundle's items that couldn't be read (left out)
};

class Session {
public:
    enum class Phase {
        Off,
        Looking,        // sender: calling; receiver: waiting (or searching for the code's network)
        Linked,         // talking to someone
        Transferring,
        Waiting,        // sender: the other side is deciding
        Done, Failed, Cancelled,
    };
    struct Status {
        Phase phase = Phase::Off;
        std::string peer, error;
        size_t done = 0, total = 0;
        int accepted = 0, declined = 0, refused = 0, received = 0;
        bool wrongCode = false;   // wireless receiver: found senders, none took the code
    };

    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // `code`: the 6 digits (wireless only). `utcOffset`: minutes, for Palm
    // calendar times given in UTC.
    bool startSend(Transport t, const Item& item, const std::string& code);
    // Several together: to a Folio as one bundle (one Accept for all), to a
    // Palm as one object the way it beams a category. `name` names that
    // object ("Personal").
    bool startSend(Transport t, const std::vector<Item>& items, const std::string& code, const std::string& name = "");
    bool startReceive(Transport t, const std::string& code, int utcOffset);
    void stop();
    bool running() const { return thread_ != nullptr; }

    Status status() const;
    bool takeIncoming(Incoming& out);
    void decide(bool accept);   // for the Folio item being shown
    bool takeStoppedByApt();

    static std::string consoleName();   // the console's user name (System Settings)
    static std::string newCode();       // six random digits

private:
    static void aptHookFn(APT_HookType hook, void* param);
    static void main(void* self);
    bool launch();
    void run();
    void runFolio(bool sending);
    void runPalm(bool sending);
    void set(Phase p, const std::string& error = std::string());
    std::vector<uint8_t> nonce();

    Transport transport_ = Transport::Wireless;
    bool sending_ = false;
    std::vector<Item> items_;
    std::string code_, name_, bundleName_;
    int utcOffset_ = 0;
    std::vector<uint8_t> seed_;
    uint32_t nonceCount_ = 0;

    mutable LightLock lock_;
    Status status_;
    std::deque<Incoming> incoming_;
    std::atomic<int> decision_{-1};   // -1 none, 0 decline, 1 accept
    Thread thread_ = nullptr;
    std::atomic<bool> quit_{false};
    aptHookCookie hook_;
    std::atomic<bool> stoppedByApt_{false};
};

} // namespace beam
