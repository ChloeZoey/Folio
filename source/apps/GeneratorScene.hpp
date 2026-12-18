#pragma once
// Password generator: random characters or a passphrase of words from the EFF
// large wordlist (romfs/eff_large_wordlist.txt). Opens from the Passwords tile
// without its password (nothing is stored but the generator's own options) or
// from a login being edited, where "Use this" fills in its password.
// Randomness: the console's PS service only, with rejection sampling (no
// modulo bias): see apps/VaultMath.hpp.

#include <functional>
#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "core/SecureMem.hpp"
#include "ui/Widgets.hpp"

class GeneratorScene : public Scene {
public:
    using Use = std::function<void(App& app, const std::string& password)>;
    explicit GeneratorScene(Use onUse = nullptr);   // without onUse: no "Use this"
    ~GeneratorScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Generator"; }
    bool usesFocus() const override { return true; }

private:
    void generate();
    double bits() const;

    Use onUse_;
    SecureString value_;   // the password shown: wipes itself
    std::string error_;
    int held_ = -1;
    BackButton back_;
};

// A password drawn so look-alikes are easy to tell apart: each character in
// its own cell, digits blue, symbols orange, capitals underlined. Wraps
// within w; returns the y below the last row.
float drawSecretText(Gfx& g, const std::string& s, float x, float y, float w, float scale, bool center);

// The passphrase word list (loaded from romfs on first use; empty if missing).
const std::vector<std::string>& passphraseWords();
