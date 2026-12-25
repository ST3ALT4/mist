// Ink on paper: white where there is light, drawn over with strokes where there is less.
import mist.surface;

struct Settings
{
    float3 ink;
    float3 paper;
    float color;   // how much of the things' own colours is left, from 0 to 1
    float spacing; // of the strokes, in units; see unit()
};
[[vk::binding(0, 2)]] ConstantBuffer<Settings> settings;

// 1 on a stroke. They waver, and end here and there, as if drawn by hand.
float strokes(float2 p, float angle, float width)
{
    float2 along = float2(cos(angle), sin(angle));
    float2 q = float2(dot(p, along), dot(p, float2(-along.y, along.x)));
    q.y += (noise(q * float2(0.12, 0.4)) - 0.5) * 1.2;
    float row = floor(q.y);
    width *= 0.6 + 0.8 * noise(float2(q.x * 0.25, row * 7.3));
    float from_middle = abs(q.y - row - 0.5);
    float soft = fwidth(p.x) + fwidth(p.y);
    return 1 - smoothstep(width * 0.5 - soft * 0.5, width * 0.5 + soft * 0.5, from_middle);
}

float3 shade(Surface s)
{
    if (s.kind == Kind::Unlit)
        return s.color;
    float light = saturate(luminance(s.light()));
    // Dark things are drawn dark, too.
    float tone = light * lerp(0.55, 1, sqrt(luminance(s.color)));
    float2 p = s.pixel / (unit() * settings.spacing);
    float ink = 0;
    if (tone < 0.60)
        ink = max(ink, strokes(p, 0.8, saturate((0.60 - tone) * 2.2 + 0.12)));
    if (tone < 0.32)
        ink = max(ink, strokes(p, -0.7, saturate((0.32 - tone) * 2.2 + 0.12)));
    // Colours are lifted like thin paint, but dark ones stay darker than light ones.
    float3 paint = settings.paper * saturate(s.color / sqrt(max(luminance(s.color), 0.01)) * 1.3);
    float3 wash = lerp(settings.paper, paint, settings.color);
    return lerp(wash, settings.ink, ink * 0.85);
}
