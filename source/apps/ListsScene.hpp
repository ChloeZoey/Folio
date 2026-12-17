#pragma once
// Lists: checklists for groceries, packing, shopping. The overview shows
// every list with its progress (the selected one's items on the top screen);
// a list shows its items with checkboxes, checked ones sinking to a Done
// section, and the top screen shows a progress ring and what's left.

#include <vector>

#include "apps/ListMath.hpp"
#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

class ListsScene : public Scene {
public:
    ListsScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Lists"; }
    void onResume(App& app) override;

    void newList(App& app);      // X, + New list, quick action: blank or a starter
    void openRecent(App& app);   // quick action: the last list opened

private:
    static int count();
    void open(App& app, int index);
    void menu(App& app, int index);   // Y or long press
    void createBlank(App& app);
    void createFrom(App& app, int starter);

    ListView list_;
    TopScroll top_;
    int held_ = -1;
    bool fromList_ = false;   // back from a list: select the one shown last
    BackButton back_;
};

class ListScene : public Scene {
public:
    explicit ListScene(int listId);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override;
    void onResume(App& app) override { (void)app; refresh(); }

    void addItems(App& app);   // the "add another" editor chain

private:
    void refresh();
    void finishSink();
    void toggle(App& app, int itemId);
    void itemMenu(App& app, int itemId);
    void editItem(App& app, int itemId);
    void selectItem(int itemId);
    int selectedItemId() const;      // -1 on the Done header or when empty
    int openPos(int itemId) const;   // position among the open items, or -1
    void switchList(int by);
    void pickUp(int itemId);         // carry with the D-pad
    void drop(bool putBack);

    int id_;
    std::vector<listmath::Row> rows_;
    ListView list_;
    TopScroll top_;
    BackButton back_;
    int held_ = -1;
    int added_ = 0;          // items added in this "add another" run
    int lastSel_ = 0;        // the top screen scrolls to a newly selected item

    int sinkId_ = 0;         // just checked: stays in place a moment, then sinks
    float sinkT_ = 0;
    float flash_ = 0;        // "All done!" celebration

    // Reordering: by touch (drag the handle) or carried with the D-pad.
    int dragId_ = 0;         // item being dragged by its handle
    int dragFrom_ = 0, dragTo_ = 0;
    float dragY_ = 0;
    int carryId_ = 0;        // item carried with the buttons
    int carryOrigin_ = 0;    // where it was picked up (B puts it back)
};

class ListEditScene : public Scene {
public:
    explicit ListEditScene(int listId);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Edit List"; }
    bool usesFocus() const override { return true; }

private:
    int id_;
    int held_ = -1;
    TopScroll top_;
};
