// Draws lines where one thing ends in front of another, and along edges.
import mist.effect;

struct Settings
{
    float3 ink;
    float width;  // in units; see unit()
    float wobble; // how far lines stray, in units
    float grain;  // roughness of the paper
};
[[vk::binding(0, 2)]] ConstantBuffer<Settings> settings;

float3 effect(float2 pixel)
{
    // The lines are drawn anew eight times a second, never quite the same.
    float2 seed = floor(time() * 8) * float2(17.3, 9.1);
    float2 q = pixel / (unit() * 14) + seed;
    float2 at = pixel + (float2(noise(q), noise(q + 31.7)) - 0.5) * 2 * settings.wobble * unit();

    float r = max(settings.width * unit(), 1) * 0.5;
    static const float2 ways[4] = {float2(1, 0), float2(0, 1), float2(0.7, 0.7), float2(0.7, -0.7)};
    float here = distance_at(at);
    float3 normal = normal_at(at);
    float line = 0;
    for (int i = 0; i < 4; ++i)
    {
        float2 o = ways[i] * r;
        // On anything flat, 1 / distance changes evenly across the screen, so the middle
        // is the mean of both sides however much the surface slants.
        float bend = abs(1 / distance_at(at + o) + 1 / distance_at(at - o) - 2 / here) * here;
        line = max(line, smoothstep(0.012, 0.03, bend));
        if (i < 2)
            line = max(line, smoothstep(0.25, 0.6, 1 - dot(normal_at(at + o), normal)));
    }
    float3 paper = color_at(pixel);
    paper *= 1 - settings.grain * noise(pixel / unit() * 0.9) * noise(pixel / unit() * 0.21);
    return lerp(paper, settings.ink, line * 0.9);
}
