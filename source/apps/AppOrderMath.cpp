#include "apps/AppOrderMath.hpp"

#include <algorithm>
#include <cctype>

namespace appOrder {

namespace {
bool sameName(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    return true;
}
} // namespace

std::vector<int> resolve(const std::vector<std::string>& saved, const std::vector<std::string>& catalog)
{
    const int n = (int)catalog.size();
    std::vector<int> order;
    std::vector<bool> used(n, false);
    for (const std::string& name : saved) {
        for (int i = 0; i < n; i++) {
            if (!used[i] && sameName(name, catalog[i])) {
                used[i] = true;
                order.push_back(i);
                break;
            }
        }
    }
    for (int i = 0; i < n; i++)
        if (!used[i]) order.push_back(i);
    return order;
}

int move(std::vector<int>& order, int from, int to)
{
    const int n = (int)order.size();
    if (n == 0) return 0;
    from = std::clamp(from, 0, n - 1);
    to = std::clamp(to, 0, n - 1);
    if (from == to) return to;
    const int v = order[from];
    order.erase(order.begin() + from);
    order.insert(order.begin() + to, v);
    return to;
}

bool isIdentity(const std::vector<int>& order)
{
    for (int i = 0; i < (int)order.size(); i++)
        if (order[i] != i) return false;
    return true;
}

} // namespace appOrder
