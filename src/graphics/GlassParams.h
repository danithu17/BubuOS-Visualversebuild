#pragma once
#include <cstddef>
#include <type_traits>

namespace visualverse::graphics {

// The upstream HLSL Params constant buffer consists of eleven float4 values.
struct alignas(16) Float4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

struct alignas(16) GlassParams {
    Float4 uA, uB, uC, uD, uE, uF, uG, uH, uI, uJ, uK;
};

static_assert(std::is_standard_layout_v<Float4>);
static_assert(sizeof(Float4) == 16);
static_assert(alignof(GlassParams) == 16);
static_assert(sizeof(GlassParams) == 176, "Must match the BubuOS HLSL Params cbuffer");

enum class GlassLayer : int {
    None = 0, Dock = 1, Menu = 2, DarkWindow = 3,
    LightWindow = 4, Text = 5, LightButton = 6,
    DarkButton = 7, DockInnerShadows = 8, NameLabel = 9
};

} // namespace visualverse::graphics
