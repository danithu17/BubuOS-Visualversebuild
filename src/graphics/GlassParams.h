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

enum class GlassLayer : float {
    None = 0.0f, Dock = 1.0f, Menu = 2.0f, DarkWindow = 3.0f,
    LightWindow = 4.0f, Text = 5.0f, LightButton = 6.0f,
    DarkButton = 7.0f, DockInnerShadows = 8.0f, NameLabel = 9.0f
};

} // namespace visualverse::graphics
