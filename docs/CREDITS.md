# Open-source credits

Folio is built on the open-source software and data below. Each item's full license text is
in Folio itself (Settings → About Folio → Open-source credits) and in this repository at the
path given.

- **libctru** 2.7.0: Access to the 3DS hardware and system services.
  - License: zlib (full text in `romfs/licenses/libctru.txt`)
  - The devkitPro team and contributors
  - [github.com/devkitPro/libctru](https://github.com/devkitPro/libctru)
- **citro3d** 1.7.1: The 3DS graphics chip.
  - License: zlib (full text in `romfs/licenses/citro3d.txt`)
  - Copyright (C) 2014-2018 fincs
  - [github.com/devkitPro/citro3d](https://github.com/devkitPro/citro3d)
- **citro2d** 1.7.0: Drawing shapes and text on both screens.
  - License: zlib (full text in `romfs/licenses/citro2d.txt`)
  - Copyright (C) 2017-2018 fincs
  - [github.com/devkitPro/citro2d](https://github.com/devkitPro/citro2d)
- **Jansson** 2.13: Reading and writing the JSON save files.
  - License: MIT (full text in `romfs/licenses/jansson.txt`)
  - Copyright (c) 2009-2020 Petri Lehtinen
  - [github.com/akheron/jansson](https://github.com/akheron/jansson)
- **Mbed TLS** 2.28.8: Encryption of your data, the app passwords, and HTTPS for Wi-Fi transfer.
  - License: Apache-2.0 (full text in `romfs/licenses/mbedtls.txt`)
  - Copyright The Mbed TLS Contributors
  - [github.com/Mbed-TLS/mbedtls](https://github.com/Mbed-TLS/mbedtls)
- **Opus (libopus)** 1.4: Compressing voice memos (speech in .opus files).
  - License: BSD-3-Clause (full text in `romfs/licenses/opus.txt`)
  - Copyright 2001-2023 Xiph.Org, Skype Limited, Octasic, Jean-Marc Valin, Timothy B.
    Terriberry, CSIRO, and others (see the notice)
  - [opus-codec.org](https://opus-codec.org)
- **Newlib**: The standard C library (built into devkitARM).
  - License: BSD-style and similar (full text in `romfs/licenses/newlib.txt`)
  - Red Hat and many contributors (see the notices)
  - [sourceware.org/newlib](https://sourceware.org/newlib)
- **quirc** 1.2+: Reading QR codes with the camera.
  - License: ISC (full text in `romfs/licenses/quirc.txt`)
  - Copyright (C) 2010-2012 Daniel Beer
  - [github.com/dlbeer/quirc](https://github.com/dlbeer/quirc)
- **QR Code generator library (C)** 1.8.0: Making the QR codes Folio shows.
  - License: MIT (full text in `romfs/licenses/qrcodegen.txt`)
  - Copyright (c) Project Nayuki
  - [nayuki.io/page/qr-code-generator-library](https://nayuki.io/page/qr-code-generator-library)
- **Noto Sans and Noto Sans Math**: The typeface for all text.
  - License: SIL Open Font License 1.1 (full text in `romfs/font/LICENSE.txt`)
  - Copyright 2022 The Noto Project Authors; Google LLC
  - [notofonts.github.io](https://notofonts.github.io)
- **SCOWL / Hunspell en_US**: The word list for suggestions, handwriting and Word guess.
  - License: SCOWL license (BSD-like) (full text in `romfs/words-LICENSE.txt`)
  - Copyright 2000-2026 Kevin Atkinson, and others (see the notice)
  - [wordlist.aspell.net](https://wordlist.aspell.net)
- **UJI Pen Characters (Version 2)**: Letter shapes from real handwriting for handwriting recognition.
  - License: CC BY 4.0 (full text in `romfs/licenses/uji-pen-characters.txt`)
  - F. Prat, M. J. Castro, D. Llorens, A. Marzal and J. M. Vilar (UJI and UPV)
  - [archive.ics.uci.edu/dataset/177](https://archive.ics.uci.edu/dataset/177)
- **EFF large wordlist**: Words for generated passphrases; the common words of Word guess.
  - License: CC BY 3.0 US (full text in `romfs/eff_large_wordlist-LICENSE.txt`)
  - Electronic Frontier Foundation
  - [eff.org/dice](https://eff.org/dice)

The UJI Pen Characters dataset is from the UCI Machine Learning Repository
(doi:10.24432/C5FG8S); Folio uses letter shapes picked from it by `tools/hw_templates.cpp`.
libopus is the 1.4 release from devkitPro's portlibs.

To add a library or data set, add it to `source/core/Credits.cpp` and its license text to
`romfs/licenses/`, then add it here.

[← Back to the README](../README.md)
