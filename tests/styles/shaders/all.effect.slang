// Uses everything that effect shaders are offered.
import mist.effect;
import common;

struct Settings
{
    float mix;
};
[[vk::binding(0, 2)]] ConstantBuffer<Settings> settings;

float3 effect(float2 pixel)
{
    float3 data = is_background(pixel) ? 0 : normal_at(pixel) * 0.5 + 0.5;
    data += frac(position_at(pixel)) * 0.1 + hash(pixel) * unit() / distance_at(pixel) + sun_visibility(position_at(pixel));
    return lerp(swap(color_at(pixel)), data, settings.mix);
}
