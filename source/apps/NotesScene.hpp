#pragma once
// Notes: Palm-style categories, pinned notes first. Text notes open in the
// keyboard editor; scribble notes open the drawing canvas. The D-pad moves
// through the list, the Circle Pad scrolls the note shown on top.

#include <vector>

#include "apps/ScribbleScene.hpp"
#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"

class NotesScene : public Scene {
public:
    NotesScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Notes"; }
    void onResume(App& app) override { (void)app; previewId_ = -1; refresh(); }

    // Opens the editor for a new text note (X); also used by the quick menu.
    void newTextNote(App& app);
    void newScribbleNote(App& app) { newScribble(app); }   // launcher quick action

private:
    void refresh();
    void open(App& app, int noteId);
    void newScribble(App& app);
    void options(App& app, int noteId);
    int selectedNote() const;   // index into notes::all(), or -1

    int category_ = -1;         // -1 = all
    std::vector<int> rows_;
    ListView list_;
    TopScroll body_;            // the selected note's text on top
    int held_ = -1;
    // Selected scribble, for the top-screen preview.
    int previewId_ = -1;
    std::vector<ScribbleScene::Stroke> preview_;
    int previewBg_ = ScribbleScene::Paper;
    BackButton back_;   // touch twin of B
};
