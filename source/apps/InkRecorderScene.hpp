#pragma once
// Handwriting samples: shows a word, you write it on the pad, and the ink is
// saved with the word to hw-samples.txt on the SD card (not encrypted). Used
// to tune the recognizer on real handwriting. Reached from Settings >
// Advanced. Nothing is learned from it.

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

private:
    void save(App& app);
    std::vector<hw::Stroke> ink_;   // pad pixels
    bool drawing_ = false;
    size_t prompt_ = 0;
    int saved_ = 0, total_ = 0, readOk_ = 0;
    std::string lastPrompt_, lastRead_;
    int held_ = -1;
    BackButton back_;   // touch twin of B
};
