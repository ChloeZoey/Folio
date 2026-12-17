#include "ui/InputMethod.hpp"

std::unique_ptr<InputMethod> createKeyboardIM();      // KeyboardIM.cpp
std::unique_ptr<InputMethod> createHandwritingIM();   // HandwritingIM.cpp

std::unique_ptr<InputMethod> createInputMethod(InputMethodId id)
{
    switch (id) {
    case InputMethodId::Handwriting: return createHandwritingIM();
    case InputMethodId::Keyboard:
    default: return createKeyboardIM();
    }
}
