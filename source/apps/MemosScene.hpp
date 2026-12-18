#pragma once
// Voice Memos: record with the microphone, play back with a scrubbable
// progress bar. The list of memos is on the touch screen (tap selects, double
// tap plays, hold or Y for Rename/Delete); the top screen shows the selected
// memo's waveform, or the live waveform while recording.
//
// A or the big button: record / stop.  X: play / pause.  B: stop playback,
// then back.  D-pad Left/Right or L/R: skip 5 s.  Recordings stop at
// 10 minutes, on HOME / sleep, and when leaving the app (they are saved).
//
// Recordings are saved as PCM .wav files and compressed to Opus in the
// background (memos::compressPending); compressed memos are decoded while
// they play (memos::Loader). "Compress old memos" in the Options sheet does
// the same for memos recorded before compression existed.

#include <map>
#include <memory>
#include <vector>

#include "apps/MemoAudio.hpp"
#include "apps/MemoStore.hpp"
#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

class MemosScene : public Scene {
public:
    MemosScene();
    ~MemosScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Voice Memos"; }
    void onResume(App& app) override { (void)app; refresh(); }
    // While recording, START stops and saves before going home.
    bool handlesStart() const override { return recording_; }
    void recordNow(App& app) { startRecording(app); }   // launcher quick action
    // Debug screenshots (core/DebugOpen).
    void debugCompressDialog(App& app) { refreshInfo(); compressOld(app); }
    void debugOptions(App& app) { options(app, selectedId()); }
    void debugPlay(App& app);

private:
    void refresh();
    int selectedId() const;            // memo id, or -1
    void startRecording(App& app);
    void finishRecording(App& app);    // after the recorder stopped
    bool saveRecording(App* app);      // app null: save without the busy popup
    bool ensureLoaded(App& app, int id);
    void unload();                     // stops playback and frees the loaded memo
    void refreshInfo();                // file formats and sizes
    void pollCompression(App& app);
    void compressOld(App& app);
    int oldCount() const;              // memos still stored as PCM and not queued
    void togglePlay(App& app, int id);
    void skip(App& app, float seconds);
    void options(App& app, int id);
    void drawWave(Gfx& g, const std::vector<uint8_t>& bars, float x, float y, float w, float h, float played,
                  u32 on, u32 off) const;

    std::unique_ptr<MemoAudio> audio_;
    MemoClip rec_;                     // the recording in progress / being saved
    MemoClip clip_;                    // the memo loaded for playback
    std::unique_ptr<memos::Loader> loader_;   // decoding clip_ (a compressed memo); before clip_ goes
    int loadedId_ = -1;
    std::map<int, memos::AudioInfo> info_;
    int compressDone_ = -1;            // memos::compressState().done when info_ was read
    bool reportCompress_ = false;      // "Compress old memos" running: say how it went
    bool debugPlay_ = false;

    bool recording_ = false;           // a recording was started and isn't saved yet
    long long recStart_ = 0;
    Memo pending_;                     // the recording's list entry, until saved
    std::vector<uint8_t> live_;        // newest waveform bars while recording

    ListView list_;
    int lastSel_ = -1;
    bool scrubbing_ = false;
    float scrubFrac_ = 0;
    float stickAcc_ = 0;   // Circle Pad scrubbing: seconds not yet applied
    int held_ = -1;                    // 0 stop, 1 play, 2 record
    BackButton back_;
};
