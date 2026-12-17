// PocketOS — a Palm-style PDA for the Nintendo 3DS.

#include "core/App.hpp"

int main()
{
    App app;
    if (app.init()) app.run();
    app.fini();
    return 0;
}
