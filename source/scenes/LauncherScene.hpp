#pragma once
// Home screen: big clock on top, touch app grid and dock on the bottom.
//
// Hold a tile (or press X on the selected one) for its quick actions, iOS
// style: a small menu beside the tile with shortcuts into the app and
// "Rearrange apps". Rearranging wobbles the tiles; drag one to a new place
// (to the screen edge, or L/R, for another page) or move it with A / D-pad /
// A. The order is kept in launcher.json (see apps/AppOrder).

#include <vector>

#include "apps/QuickActions.hpp"
#include "core/Scene.hpp"
#include "scenes/Glance.hpp"

class LauncherScene : public Scene {
public:
    LauncherScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    bool handlesStart() const override { return true; }
    const char* title() const override { return "Folio"; }
    void onResume(App& app) override;

private:
    // Slots are places on the grid (page * 12 + row * 4 + column); order_
    // maps each slot to the app (catalog index) shown there.
    int appAt(int slot) const { return order_[slot]; }
    void open(App& app, int slot);
    int cellAt(int x, int y) const;   // slot under a touch point, or -1
    bool onIcon(int x, int y) const;  // inside a tile's icon (not its label or the gaps)
    int pageCount() const;
    void goToPage(int page, bool keepSlot);
    void navigate(const Input& in);   // D-pad / Circle Pad / L / R move selected_
    void updatePaging(const Input& in, float dt);

    // Quick-action menu
    void openMenu(int slot, bool byTouch);
    void closeMenu();
    void updateMenu(App& app, const Input& in);
    void runMenuRow(App& app, int row);
    int menuRows() const { return (int)menuActs_.size() + 1; }   // + "Rearrange apps"
    void menuRect(float& x, float& y, float& w, float& h) const;
    bool menuRowRect(int row, float& x, float& y, float& w, float& h) const;
    int menuRowAt(int x, int y) const;
    void drawMenu(Gfx& g);

    // Rearranging
    void startEditing();
    void stopEditing();
    void updateEditing(App& app, const Input& in, float dt);
    void lift(int slot, bool byTouch);
    void drop(bool cancel);
    int slotOfApp(int app) const;

    void animate(float dt);
    void drawGlanceTop(Gfx& g);   // clock, today at a glance, the selected app in a strip
    void drawTile(Gfx& g, int app, float cx, float cy, float scale, float angle, bool selected, bool label);

    std::vector<int> order_;
    std::vector<float> posX_, posY_;   // per app: drawn cell origin in page space (eases to its slot)
    bool posReady_ = false;

    int selected_ = 0;        // slot
    bool exitHeld_ = false;
    int pressedCell_ = -1;   // tile under a held stylus, for the press-in look
    bool findHeld_ = false;
    bool lockHeld_ = false;
    float t_ = 0.0f;
    int page_ = 0;            // page the grid rests on
    float scroll_ = 0.0f;     // drawn offset in pixels (animates toward page_ * width)
    bool swiping_ = false;
    bool started_ = false;    // first update ran

    // Quick-action menu
    bool menuOpen_ = false;
    int menuSlot_ = -1;
    std::vector<quick::Action> menuActs_;
    int menuSel_ = -1;        // row highlighted by the D-pad (-1 = none yet)
    int menuHover_ = -1;      // row under the stylus
    bool menuTouch_ = false;  // the long press that opened it is still down
    float menuT_ = 0.0f;      // 0..1 open animation

    // Rearranging
    bool editing_ = false;
    float editT_ = 0.0f;      // 0..1 fade of the edit-mode look
    int lifted_ = -1;         // app being moved, or -1
    bool dragTouch_ = false;  // moved with the stylus (else with the buttons)
    int pressSlot_ = -1;      // tile the current touch began on (edit mode)
    float grabX_ = 0, grabY_ = 0;   // stylus offset inside the lifted cell
    float dragX_ = 0, dragY_ = 0;   // lifted cell origin on screen while dragging
    float edgeTime_ = 0.0f;   // how long a dragged tile has waited at a screen edge
    std::vector<int> before_; // order when the tile was lifted (B puts it back)
    bool doneHeld_ = false, resetHeld_ = false;

    Glance glance_;   // today at a glance (Settings: "Today on home screen")
};
