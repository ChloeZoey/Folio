#include "ui/InputMethod.hpp"

std::unique_ptr<InputMethod> createKeyboardIM();      // KeyboardIM.cpp
std::unique_ptr<InputMethod> createHandwritingIM(bool learn);   // HandwritingIM.cpp

std::unique_ptr<InputMethod> createInputMethod(InputMethodId id)
{
    switch (id) {
    case InputMethodId::Handwriting: return createHandwritingIM(true);
    case InputMethodId::Keyboard:
    default: return createKeyboardIM();
    }
}

std::unique_ptr<InputMethod> createPrivateInputMethod(InputMethodId id)
{
    if (id == InputMethodId::Handwriting) return createHandwritingIM(false);
    return createPasswordKeyboard();
}
