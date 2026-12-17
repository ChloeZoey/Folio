#pragma once
// Scribble note: draw with the stylus on the touch screen; the top screen
// shows the page. Strokes are painted once into an offscreen texture, so even
// a dense page costs one image per frame. Saved to scribbles/<id>.bin.

#include <citro2d.h>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Scene.hpp"

class ScribbleScene : public Scene {
public:
    ScribbleScene(int noteId, bool isNew);
    ~ScribbleScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawOffscreen(Gfx& g) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Scribble"; }

    struct Pt { int16_t x, y; };
    struct Stroke { uint32_t color; uint8_t width; std::vector<Pt> pts; };

    void debugSeed();   // sample strokes for screenshots
    const std::vector<Stroke>& strokes() const { return strokes_; }

    static std::string encode(const std::vector<Stroke>& strokes);
    static bool decode(const std::string& data, std::vector<Stroke>& strokes);

private:
    void close(App& app);
    void redrawAll() { needClear_ = true; }
    void eraseAt(float x, float y);

    int id_;
    bool isNew_;
    std::vector<Stroke> strokes_;
    bool drawing_ = false;
    bool dirty_ = false;
    int color_ = 0;
    int size_ = 1;
    bool eraser_ = false;
    int held_ = -1;

    // Offscreen canvas
    C3D_Tex tex_;
    C3D_RenderTarget* target_ = nullptr;
    Tex3DS_SubTexture sub_;
    C2D_Image img_;
    bool needClear_ = true;
    size_t doneStroke_ = 0, donePoint_ = 0;   // how much is already painted
};
