#include <cppsl/core.hxx>
#include <cppsl/math.hxx>

using namespace cppsl;

struct VSInput
{
    [[cppsl::location(0)]] float weight;
};

struct VSOutput
{
    [[cppsl::position]] float4 position;
};

float sum_values(float base)
{
    float2 vertices[3];
    vertices[0] = float2{base, base + 1.0f};
    vertices[1] = float2{base + 2.0f, base + 3.0f};
    vertices[2] = vertices[0] + vertices[1];
    int2 signed_vectors[2];
    uint3 unsigned_vectors[2];
    bool4 masks[2];
    float4x4 matrices[2];
    float2 grid[2][3];
    float values[4];
    values[0] = base;
    values[1] = base + 1.0f;
    values[2] = base + 2.0f;
    values[3] = base + 3.0f;
    float result = 0.0f;
    int i = 0;
    while(i < 4)
    {
        result += values[i];
        i += 1;
    }
    return result + vertices[2].x;
}

[[cppsl::vertex]]
VSOutput main_vs(VSInput vertex_data)
{
    VSOutput result;
    result.position = float4{sum_values(vertex_data.weight), 0.0f, 0.0f, 1.0f};
    return result;
}
