# PocketOS

A Palm-Pilot-style PDA for the Nintendo 3DS (homebrew), styled after the 3DS system UI.

## Building

The toolchain runs in a container — nothing to install besides podman.

    ./build.sh          # builds PocketOS.3dsx
    ./build.sh clean    # any make target works
    ./build.sh shell    # shell inside the toolchain container
    ./run.sh            # build + launch in Azahar (flatpak)

Emulator: `flatpak install flathub org.azahar_emu.Azahar`

On hardware: copy `PocketOS.3dsx` to `sdmc:/3ds/` and launch from the Homebrew Launcher.

## Controls

| Input | Action |
|---|---|
| Stylus | Tap an app to open it |
| D-Pad / Circle Pad | Move the selection |
| A / B | Open / back |
| Y | Find (coming soon) |
| SELECT | Lock (coming soon) |
| START | Back to launcher; exits from the launcher |

## Code layout

    source/core/    App (main loop, scene stack, transitions), Input, Clock, SystemStatus
    source/ui/      Gfx (drawing + stereo depth), Theme, Widgets, Icons, Segment (LCD digits)
    source/apps/    AppRegistry — the list of apps on the launcher
    source/scenes/  LauncherScene, PlaceholderScene
