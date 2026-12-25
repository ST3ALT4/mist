// Few colours, mixed by a regular pattern of dots, as old consoles did.
import mist.effect;

struct Settings
{
    int levels;    // of each of red, green and blue
    float pattern; // strength of the dots, from 0 to 1
    float outline; // darkness of the edges of things, from 0 to 1
};
[[vk::binding(0, 2)]] ConstantBuffer<Settings> settings;

// A 4x4 Bayer matrix, from 0 to 1.
float bayer(uint2 p)
{
    static const uint m[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    return (float(m[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16;
}

float3 effect(float2 pixel)
{
    float3 color = color_at(pixel);

    // Darkens the far side of an edge, which leaves what is in front its shape.
    float here = distance_at(pixel), nearest = here;
    static const float2 ways[4] = {float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1)};
    for (int i = 0; i < 4; ++i)
        nearest = min(nearest, distance_at(pixel + ways[i]));
    color *= 1 - settings.outline * step(nearest * 1.04, here);

    // Steps are even to the eye when taken from the square root.
    float steps = max(float(settings.levels), 2) - 1;
    float3 c = sqrt(saturate(color)) * steps;
    c = floor(c + lerp(0.5, bayer(uint2(pixel)), settings.pattern)) / steps;
    return c * c;
}
