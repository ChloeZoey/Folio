#pragma once
// "Battery low: back up your data now?" Offered once per discharge, when the
// battery runs low and the console isn't charging; plugging in resets it.
// Settings › Low battery reminder turns it off.

class App;
class SystemStatus;

namespace battery {

// Every frame (App::update). `canAsk`: nothing else is in the way (no lock
// screen, alarm, dialog, transition or nightstand), so the question may
// appear now; otherwise it waits.
void tick(App& app, const SystemStatus& status, bool canAsk);

} // namespace battery
