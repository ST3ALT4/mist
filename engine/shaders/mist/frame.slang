// What every shader can read: the camera, the time, the screen and the lights, which
// are one sun with a shadow map and a few point lights.
module mist_frame;

static const int kMaxPointLights = 8;

public struct PointLight
{
    public float4 position_radius;
    public float4 color;
};

// Must match the Frame struct in lighting.cpp.
public struct Frame
{
    public float4x4 view_proj;
    public float4x4 inverse_view_proj;
    public float4x4 shadow_view_proj;
    public float4 size;     // of the picture in pixels. zw: 1 / size of the image that holds it, which may be larger
    public float4 depth;    // distance = x / (depth + y). z: seconds the game has run. w: see unit()
    public float4 eye;      // the camera
    public float4 ahead;    // the way the camera looks
    public float4 to_sun;   // w: size of a shadow map pixel in the world
    public float4 sun_side; // horizontal direction toward the sun. w: size of a shadow map pixel in uv
    public float4 sun_color;
    public float4 ambient;  // w: number of point lights
    public PointLight lights[kMaxPointLights];
};

[[vk::binding(0, 0)]] public ConstantBuffer<Frame> frame;
[[vk::binding(1, 0)]] Sampler2DShadow shadow_map;

// Seconds the game has run, for things that move.
public float time() { return frame.depth.z; }

// How many pixels 1/720 of the picture's height is. Lines measured in these look equally
// thick on every screen. Below 1 at low resolutions.
public float unit() { return frame.depth.w; }

public float luminance(float3 color) { return dot(color, float3(0.2126, 0.7152, 0.0722)); }

// A random-looking number from 0 to 1 that is always the same for the same `p`.
public float hash(float2 p)
{
    float3 q = frac(float3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

// Smooth noise from 0 to 1, with bumps about 1 in size.
public float noise(float2 p)
{
    float2 i = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x),
                lerp(hash(i + float2(0, 1)), hash(i + float2(1, 1)), f.x), f.y);
}

// 1 in sunlight, 0 in shadow. The caller has moved `p` clear of its own surface;
// the samples below reach about 2 shadow map pixels to each side.
public float sun_visibility(float3 p)
{
    float3 clip = mul(frame.shadow_view_proj, float4(p, 1)).xyz;
    float2 uv = clip.xy * 0.5 + 0.5;
    float o = 0.5 * frame.sun_side.w;
    float lit = 0.25 * (shadow_map.SampleCmpLevelZero(uv + float2(-o, -o), clip.z) +
                        shadow_map.SampleCmpLevelZero(uv + float2(o, -o), clip.z) +
                        shadow_map.SampleCmpLevelZero(uv + float2(-o, o), clip.z) +
                        shadow_map.SampleCmpLevelZero(uv + float2(o, o), clip.z));
    // Shadows fade out at the edge of the map, far from the camera's target.
    float edge = max(abs(clip.x), abs(clip.y));
    return lerp(lit, 1, smoothstep(0.9, 1.0, edge));
}

public float3 light_falloff(PointLight light, float3 to_light)
{
    float radius = light.position_radius.w;
    float x = saturate(1 - dot(to_light, to_light) / (radius * radius));
    return light.color.rgb * x * x;
}
