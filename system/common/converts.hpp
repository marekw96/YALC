#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

std::optional<uint16_t> to_uint16(std::string_view sv);
std::optional<uint32_t> to_uint32(std::string_view sv);
std::optional<int> to_int(std::string_view sv);
