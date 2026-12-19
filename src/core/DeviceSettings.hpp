#pragma once
#include <array>
namespace mtg {
// Stable IDs: append new faces rather than reordering existing saved choices.
inline constexpr unsigned afterDarkFace=12;
inline constexpr unsigned cinderHexFace=13;
inline constexpr unsigned faceDesignCount=cinderHexFace+1;
inline constexpr unsigned defaultFaceDesign=0;
inline constexpr unsigned defaultBrightness=100;
inline constexpr unsigned duelColorCount=8;
inline constexpr std::array<unsigned,2> defaultDuelColors{0,1};
}
