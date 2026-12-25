// For effect shaders, which change the finished picture. Such a shader is a file
// shaders/<name>.effect.slang in a game, with this function:
//
//     import mist.effect;
//     float3 effect(float2 pixel) { return color_at(pixel); }
//
// `pixel` is measured from the top left; the middle of the first pixel is at 0.5, 0.5.
module mist_effect;
__exported import mist.frame;

[[vk::binding(0, 1)]] Sampler2D color_image;
[[vk::binding(1, 1)]] Sampler2D depth_image;

float2 to_uv(float2 pixel) { return clamp(pixel, 0.5, ceil(frame.size.xy) - 0.5) * frame.size.zw; }

float raw_depth_at(float2 pixel) { return depth_image.SampleLevel(to_uv(pixel), 0).r; }

// The picture as the effect before this one left it. Linear, and may exceed 1. Between
// pixels it blends.
public float3 color_at(float2 pixel) { return color_image.SampleLevel(to_uv(pixel), 0).rgb; }

// Metres ahead of the camera. Things drawn with Sprite::blend are not seen here.
public float distance_at(float2 pixel) { return frame.depth.x / (raw_depth_at(pixel) + frame.depth.y); }

// Nothing was drawn here: only the background is seen.
public bool is_background(float2 pixel) { return raw_depth_at(pixel) >= 1; }

// What is seen there, in the world. Far away, but not infinitely, for the background.
public float3 position_at(float2 pixel)
{
    float4 p = mul(frame.inverse_view_proj, float4(pixel / frame.size.xy * 2 - 1, raw_depth_at(pixel), 1));
    return p.xyz / p.w;
}

// The way the surface seen there faces, worked out from its neighbours. Toward the
// camera for the background.
public float3 normal_at(float2 pixel)
{
    if (is_background(pixel))
        return -frame.ahead.xyz;
    // On each axis, the neighbour that is nearer in depth is likely on the same surface.
    float3 p = position_at(pixel);
    float3 l = p - position_at(pixel - float2(1, 0)), r = position_at(pixel + float2(1, 0)) - p;
    float3 u = p - position_at(pixel - float2(0, 1)), d = position_at(pixel + float2(0, 1)) - p;
    float3 across = dot(l, l) < dot(r, r) ? l : r;
    float3 down = dot(u, u) < dot(d, d) ? u : d;
    float3 n = cross(down, across);
    float size = length(n);
    return size > 0 ? n / size : -frame.ahead.xyz;
}
