// The lighting shared by everything that is drawn: one sun with a shadow map and
// a few point lights. Must match the Frame struct in lighting.cpp.
module lighting;

static const int kMaxPointLights = 8;

public struct PointLight
{
    public float4 position_radius;
    public float4 color;
};

public struct Frame
{
    public float4x4 view_proj;
    public float4x4 shadow_view_proj;
    public float4 eye;      // the camera
    public float4 to_sun;   // w: size of a shadow map pixel in the world
    public float4 sun_side; // horizontal direction toward the sun. w: size of a shadow map pixel in uv
    public float4 sun_color;
    public float4 ambient;  // w: number of point lights
    public PointLight lights[kMaxPointLights];
};

[[vk::binding(0, 0)]] public ConstantBuffer<Frame> frame;
[[vk::binding(1, 0)]] Sampler2DShadow shadow_map;

// 1 in sunlight, 0 in shadow. The caller has moved `p` clear of its own surface;
// the samples below reach about 2 shadow map pixels to each side.
float sun_visibility(float3 p)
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

float3 light_falloff(PointLight light, float3 to_light)
{
    float radius = light.position_radius.w;
    float x = saturate(1 - dot(to_light, to_light) / (radius * radius));
    return light.color.rgb * x * x;
}

// Light on a surface with a real direction: models, ground, walls.
public float3 light_surface(float3 p, float3 n)
{
    float facing = dot(n, frame.to_sun.xyz);
    float3 sum = frame.ambient.rgb * lerp(0.7, 1, n.y * 0.5 + 0.5); // less from below, to show the shape
    if (facing > 0)
    {
        // Stepping off the surface keeps it from shadowing itself. The more it
        // slants away from the sun, the further that has to be.
        float slant = sqrt(saturate(1 - facing * facing));
        float3 clear = p + n * frame.to_sun.w * (2.5 * slant + 0.5);
        sum += frame.sun_color.rgb * facing * sun_visibility(clear);
    }
    for (int i = 0; i < int(frame.ambient.w); ++i)
    {
        float3 to_light = frame.lights[i].position_radius.xyz - p;
        sum += light_falloff(frame.lights[i], to_light) * saturate(dot(n, normalize(to_light)));
    }
    return sum;
}

// Light on a standing sprite: a flat card that stands for something round, so the
// way the card faces must not show.
// - The sun lights it as it lights level ground, so that it fits its surroundings
//   and does not change as the camera turns.
// - Its shadow is cast by a card turned to the sun instead of the camera
//   (caster_card in light_math.cpp), which gives a full silhouette from any side.
// - `axis` is the point at this height on the line the two cards turn about. Only
//   there is a shadow looked up, a little toward the sun and off the ground: in
//   front of its own card, so it never shadows itself, while shadows of other
//   things climb it from the feet.
public float3 light_standing(float3 p, float3 axis)
{
    float3 clear = axis + (frame.sun_side.xyz + float3(0, 1, 0)) * 3 * frame.to_sun.w;
    float3 sum = frame.ambient.rgb + frame.sun_color.rgb * saturate(frame.to_sun.y) * sun_visibility(clear);
    for (int i = 0; i < int(frame.ambient.w); ++i)
        sum += light_falloff(frame.lights[i], frame.lights[i].position_radius.xyz - p);
    return sum;
}
