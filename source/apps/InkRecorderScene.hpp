#pragma once
// Handwriting samples: collects real ink from several writers to tune the
// recognizer. First pick (or add) the writer, then write each prompt on the
// pad; every sample is saved with its prompt to hw-samples/<writer>.txt on
// the SD card (not encrypted). Each writer resumes where they stopped.
// Reached from Settings > Advanced. Nothing is learned from it.
//
// File format (one file per writer):
//   # hw-samples writer=Sam hand=left next=12        header: traits + resume point
//   word<TAB>x,y x,y|x,y ...<TAB>t t|t ...          one line per sample
// Points are pad pixels, strokes separated by '|'. The optional third field
// has a time for each point: milliseconds since the sample's first touch.

#include <3ds/types.h>
#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "hw/Handwriting.hpp"

class InkRecorderScene : public Scene {
public:
    InkRecorderScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Handwriting samples"; }
    bool usesFocus() const override { return phase_ != Phase::Record; }   // the pad uses A itself

private:
    enum class Phase { Pick, Hand, Record };
    struct Writer {
        std::string label;   // file name without ".txt"
        std::string hand;    // "left", "right" or ""
        size_t next = 0;     // prompt to resume at
        int samples = 0;
    };

    void loadWriters();
    void newWriter(App& app);
    void createWriter(App& app, const std::string& hand);
    void startRecording(size_t writer);
    void writeFile(App& app);
    void save(App& app);
    void advance(App& app);
    void updatePick(App& app, const Input& in, bool backTap);
    void updateHand(App& app, const Input& in, bool backTap);
    void updateRecord(App& app, const Input& in, bool backTap);
    void drawPick(Gfx& g);
    void drawHand(Gfx& g);
    void drawRecord(Gfx& g);
    const char* prompt() const;

    Phase phase_ = Phase::Pick;
    std::vector<Writer> writers_;
    size_t page_ = 0;          // picker page
    std::string pending_;      // label of a writer being added
    size_t cur_ = 0;           // writer being recorded
    std::string body_;         // the writer's sample lines

    std::vector<hw::Stroke> ink_;          // pad pixels
    std::vector<std::vector<int>> times_;  // ms since the first touch, per point
    u64 inkStart_ = 0;
    bool drawing_ = false;
    int saved_ = 0, readOk_ = 0;
    std::string lastPrompt_, lastRead_;
    int held_ = -1;
    BackButton back_;   // touch twin of B
};
