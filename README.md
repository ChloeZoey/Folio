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
