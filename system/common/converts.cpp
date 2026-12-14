#include "converts.hpp"

#include <charconv>

namespace {

template <typename T>
std::optional<T> parse_number(std::string_view sv)
{
    if (sv.empty()) {
        return std::nullopt;
    }

    T value{};
    const auto* begin = sv.data();
    const auto* end = sv.data() + sv.size();
    auto [ptr, ec] = std::from_chars(begin, end, value);

    if (ec == std::errc{} && ptr == end) {
        return value;
    }
    return std::nullopt;
}

} // namespace

std::optional<uint16_t> to_uint16(std::string_view sv)
{
    return parse_number<uint16_t>(sv);
}

std::optional<uint32_t> to_uint32(std::string_view sv)
{
    return parse_number<uint32_t>(sv);
}

std::optional<int> to_int(std::string_view sv)
{
    return parse_number<int>(sv);
}
