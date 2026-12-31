#pragma once
#include <cstdint>
#include <string>
#include <vector>
// true when xbe is a European release's default.xbe (En/It/Nl/Sv, or Spain's), now laid out as the USA one
bool AdaptEurope(const std::string& sha1, std::vector<uint8_t>& xbe);
