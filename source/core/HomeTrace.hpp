#pragma once
// Step-by-step log of switching to the HOME Menu (trace.txt); see HomeTrace.cpp.
namespace hometrace {
void beforeGraphics();   // call before C3D_Init
void beforeSound();      // call before sound::init (ndspInit)
void afterSound();
void fini();
}
