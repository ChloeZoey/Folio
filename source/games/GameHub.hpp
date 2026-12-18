#pragma once
// What a game tells the Games hub about itself (written into its save as the
// "hub" object, see GameList.hpp). Pure: the games' Logic files build one
// from their state, so the host tests can check the wording.

#include <cstdio>
#include <string>
#include <vector>

namespace games {

struct Hub {
    std::string status;               // one short line under the game's name
    std::vector<std::string> lines;   // up to kHubLines, on the top screen
};
constexpr int kHubLines = 4;

// "4:12", "1:02:03".
inline std::string hubClock(double secs)
{
    const long s = secs > 0 ? (long)secs : 0;
    char buf[24];
    if (s >= 3600) snprintf(buf, sizeof buf, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    else snprintf(buf, sizeof buf, "%ld:%02ld", s / 60, s % 60);
    return buf;
}

// "18,420".
inline std::string hubNumber(long v)
{
    char buf[24];
    if (v < 0) v = 0;
    if (v < 1000) snprintf(buf, sizeof buf, "%ld", v);
    else if (v < 1000000) snprintf(buf, sizeof buf, "%ld,%03ld", v / 1000, v % 1000);
    else snprintf(buf, sizeof buf, "%ld,%03ld,%03ld", v / 1000000, v / 1000 % 1000, v % 1000);
    return buf;
}

// A count with its noun: "1 game", "3 games".
inline std::string hubCount(long n, const char* one, const char* many)
{
    return hubNumber(n) + " " + (n == 1 ? one : many);
}

} // namespace games
