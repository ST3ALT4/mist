// Shows a picture of low resolution on the whole screen, with hard pixels.
import mist.effect;

struct Settings
{
    float scale;
};
[[vk::binding(0, 2)]] ConstantBuffer<Settings> settings;

float3 effect(float2 pixel) { return color_at(floor(pixel / settings.scale) + 0.5); }
