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

    // File format: "SCB2", background byte, then the strokes. Older "SCB1"
    // files (no background byte) read as Paper.
    static std::string encode(const std::vector<Stroke>& strokes, int background);
    static bool decode(const std::string& data, std::vector<Stroke>& strokes, int* background = nullptr);

    // Page backgrounds, shared with the Notes preview so both use one definition.
    enum Background { Paper, White, Grid, Blackboard, Night, BgCount };
    static const char* bgName(int bg);
    static bool bgDark(int bg);
    static uint32_t bgColor(int bg);
    // Inks are saved in their light-page colors and adapted to dark pages when drawn.
    static uint32_t inkOn(uint32_t color, int bg);
    // Draws the page (color plus ruling) for a 320x200 canvas at (x, y), scaled by k.
    static void drawPage(Gfx& g, float x, float y, float k, int bg);

private:
    void close(App& app);
    void redrawAll() { needClear_ = true; }
    void eraseAt(float x, float y);
    void setBackground(int bg);
    void pickBackground(App& app);   // the page menu: backgrounds, title, clear
    void editTitle(App& app);
    void confirmClear(App& app);

    int id_;
    bool isNew_;
    std::vector<Stroke> strokes_;
    bool drawing_ = false;
    bool dirty_ = false;
    int color_ = 0;
    int size_ = 1;
    bool eraser_ = false;
    int held_ = -1;
    int bg_ = Paper;

    // Offscreen canvas
    C3D_Tex tex_;
    C3D_RenderTarget* target_ = nullptr;
    Tex3DS_SubTexture sub_;
    C2D_Image img_;
    bool needClear_ = true;
    size_t doneStroke_ = 0, donePoint_ = 0;   // how much is already painted
};
