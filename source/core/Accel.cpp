#include "core/Accel.hpp"

#include <3ds.h>

namespace accel {

namespace {
int g_users = 0;
}

void acquire()
{
    if (g_users++ == 0) HIDUSER_EnableAccelerometer();
}

void release()
{
    if (g_users > 0 && --g_users == 0) HIDUSER_DisableAccelerometer();
}

} // namespace accel
