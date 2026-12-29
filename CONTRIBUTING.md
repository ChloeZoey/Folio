# Contributing

Bug reports, ideas and pull requests are welcome.

## Reporting a bug

Open an issue with:

- what you did, what you expected and what happened;
- the Folio version (Settings → About Folio, or the release you installed);
- the console (Old/New 3DS or 2DS) and whether you used the `.3dsx` or the `.cia`;
- `sdmc:/3ds/Folio/trace.txt` if Folio crashed or froze (check it holds nothing private
  before you attach it).

Security problems: see [SECURITY.md](SECURITY.md) instead.

## Building and testing

See [Building and developing Folio](docs/BUILDING.md). In short:

```sh
./build.sh          # Folio.3dsx, in devkitPro's container (needs podman)
./build.sh cia      # also Folio.cia
tools/test.sh       # host tests (g++, plus libopus, OpenSSL and jansson for some)
```

Debug builds can open a screen directly and seed demo data; see
[Screenshots and debugging](docs/BUILDING.md#screenshots-and-debugging).

## Pull requests

- Keep changes focused; one feature or fix per pull request.
- Match the existing style: the code layout is described in
  [docs/BUILDING.md](docs/BUILDING.md#code-layout), and new screens should look like the
  ones around them in both light and dark themes.
- Folio should stay smooth on an **Old 3DS** (268 MHz): avoid allocating every frame and
  measure anything heavy. So far it has only been tested on a New 3DS XL, so a report from an
  Old 3DS is welcome.
- Add or update host tests for pure logic (`tests/`, wired into `tools/test.sh`), and
  make sure `./build.sh` builds without warnings and `tools/test.sh` passes.
- Update the docs: the README's app list, the page in `docs/` the change belongs to, and
  `docs/HARDWARE_TEST.md` for anything that needs a real console to check.
- New third-party code or data needs a compatible license, an entry in
  `source/core/Credits.cpp`, and its license text in `romfs/licenses/`.

By contributing you agree that your contribution is licensed under the
[GNU General Public License, version 3 or later](LICENSE), like the rest of Folio's own
code.
