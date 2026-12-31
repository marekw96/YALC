#pragma once

#include <string>
#include <string_view>

// Extract the next '\n'-delimited line from rest; mirrors std::getline semantics.
inline bool nextLine(std::string_view& rest, std::string& out)
{
    if (rest.empty()) {
        return false;
    }

    const auto pos = rest.find('\n');
    if (pos == std::string_view::npos) {
        out.assign(rest.data(), rest.size());
        rest = {};
        return true;
    }

    out.assign(rest.data(), pos);
    rest.remove_prefix(pos + 1);
    return true;
}
