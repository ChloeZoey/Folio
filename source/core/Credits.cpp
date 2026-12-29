#include "core/Credits.hpp"

#include "core/Version.hpp"

namespace credits {

// Versions are those of the devkitPro packages Folio is built with.
const std::vector<Credit>& all()
{
    static const std::vector<Credit> kAll = {
        {"Folio", FOLIO_VERSION, "This app. Free software: use, change and share it", "GPL-3.0-or-later",
         "Copyright (C) 2026 ChloeZoey", "", "romfs:/licenses/folio.txt"},
        {"libctru", "2.7.0", "Access to the 3DS hardware and system services", "zlib",
         "The devkitPro team and contributors", "github.com/devkitPro/libctru", "romfs:/licenses/libctru.txt"},
        {"citro3d", "1.7.1", "The 3DS graphics chip", "zlib", "Copyright (C) 2014-2018 fincs",
         "github.com/devkitPro/citro3d", "romfs:/licenses/citro3d.txt"},
        {"citro2d", "1.7.0", "Drawing shapes and text on both screens", "zlib", "Copyright (C) 2017-2018 fincs",
         "github.com/devkitPro/citro2d", "romfs:/licenses/citro2d.txt"},
        {"Jansson", "2.13", "Reading and writing the JSON save files", "MIT",
         "Copyright (c) 2009-2020 Petri Lehtinen", "github.com/akheron/jansson", "romfs:/licenses/jansson.txt"},
        {"Mbed TLS", "2.28.8", "Encryption of your data, the app passwords, and HTTPS for Wi-Fi transfer",
         "Apache-2.0", "Copyright The Mbed TLS Contributors", "github.com/Mbed-TLS/mbedtls",
         "romfs:/licenses/mbedtls.txt"},
        {"Opus (libopus)", "1.4", "Compressing voice memos (speech in .opus files)", "BSD-3-Clause",
         "Copyright 2001-2023 Xiph.Org, Skype Limited, Octasic, Jean-Marc Valin, Timothy B. Terriberry, CSIRO, "
         "and others (see the notice)", "opus-codec.org", "romfs:/licenses/opus.txt"},
        {"Newlib", "", "The standard C library (built into devkitARM)", "BSD-style and similar",
         "Red Hat and many contributors (see the notices)", "sourceware.org/newlib", "romfs:/licenses/newlib.txt"},
        {"quirc", "1.2+", "Reading QR codes with the camera", "ISC",
         "Copyright (C) 2010-2012 Daniel Beer", "github.com/dlbeer/quirc", "romfs:/licenses/quirc.txt"},
        {"QR Code generator library (C)", "1.8.0", "Making the QR codes Folio shows", "MIT",
         "Copyright (c) Project Nayuki", "nayuki.io/page/qr-code-generator-library",
         "romfs:/licenses/qrcodegen.txt"},
        {"Noto Sans and Noto Sans Math", "", "The typeface for all text", "SIL Open Font License 1.1",
         "Copyright 2022 The Noto Project Authors; Google LLC", "notofonts.github.io", "romfs:/font/LICENSE.txt"},
        {"SCOWL / Hunspell en_US", "", "The word list for suggestions, handwriting and Word guess", "SCOWL license (BSD-like)",
         "Copyright 2000-2026 Kevin Atkinson, and others (see the notice)", "wordlist.aspell.net",
         "romfs:/words-LICENSE.txt"},
        {"UJI Pen Characters (Version 2)", "", "Letter shapes from real handwriting for handwriting recognition",
         "CC BY 4.0", "F. Prat, M. J. Castro, D. Llorens, A. Marzal and J. M. Vilar (UJI and UPV)",
         "archive.ics.uci.edu/dataset/177", "romfs:/licenses/uji-pen-characters.txt"},
        {"EFF large wordlist", "", "Words for generated passphrases; the common words of Word guess", "CC BY 3.0 US",
         "Electronic Frontier Foundation", "eff.org/dice", "romfs:/eff_large_wordlist-LICENSE.txt"},
    };
    return kAll;
}

} // namespace credits
