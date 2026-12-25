// Uses everything that surface shaders are offered.
import mist.surface;
import common;

struct Settings
{
    float amount;
    float3 tint;
    int steps;
    float2 pair;
    bool on;
    uint whole;
    float4 four;
};
[[vk::binding(0, 2)]] ConstantBuffer<Settings> settings;

float3 shade(Surface s)
{
    float3 c = s.color * (s.ambient() + s.lamps() + floor(s.sun() * settings.steps) / max(settings.steps, 1));
    c += noise(s.pixel + s.uv + s.position.xz + time()) * settings.amount;
    return settings.on ? swap(c) * settings.tint : c + settings.pair.xyx + settings.four.xyz * settings.whole;
}
