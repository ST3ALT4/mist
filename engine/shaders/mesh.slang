// Static models. Compiled together with a surface shader, which has shade().
import mist.surface;

struct Vertex
{
    [[vk::location(0)]] float3 position;
    [[vk::location(1)]] float3 normal;
    [[vk::location(2)]] float2 uv;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float3 world;
    [[vk::location(1)]] float3 normal;
    [[vk::location(2)]] float2 uv;
};

struct Push
{
    float4x4 model;
    float4 color;
    float alpha_cutoff;
};

[[vk::push_constant]] ConstantBuffer<Push> push;
[[vk::binding(0, 1)]] Sampler2D base_color;

[shader("vertex")]
Varyings vs_main(Vertex v)
{
    // The matrix's columns. Reading its elements directly gives zeros on Adreno 810.
    float3 x = mul(push.model, float4(1, 0, 0, 0)).xyz;
    float3 y = mul(push.model, float4(0, 1, 0, 0)).xyz;
    float3 z = mul(push.model, float4(0, 0, 1, 0)).xyz;

    Varyings o;
    o.world = mul(push.model, float4(v.position, 1)).xyz;
    o.position = mul(frame.view_proj, float4(o.world, 1));
    // Normals stay at right angles to the surface even when the scale is uneven.
    float3 yz = cross(y, z);
    o.normal = (yz * v.normal.x + cross(z, x) * v.normal.y + cross(x, y) * v.normal.z) * sign(dot(x, yz));
    o.uv = v.uv;
    return o;
}

float3 shade(Varyings v, bool front, float3 color)
{
    Surface s;
    s.color = color;
    s.position = v.world;
    s.normal = normalize(v.normal) * (front ? 1 : -1);
    s.uv = v.uv;
    s.pixel = v.position.xy;
    s.kind = Kind::Solid;
    s.axis = v.world;
    return shade(s);
}

[shader("fragment")]
float4 fs_opaque(Varyings v, bool front : SV_IsFrontFace) : SV_Target
{
    return float4(shade(v, front, base_color.Sample(v.uv).rgb * push.color.rgb), 1);
}

// Separate, because a shader that may discard is slower on phones.
[shader("fragment")]
float4 fs_masked(Varyings v, bool front : SV_IsFrontFace) : SV_Target
{
    float4 c = base_color.Sample(v.uv) * push.color;
    if (c.a < push.alpha_cutoff)
        discard;
    return float4(shade(v, front, c.rgb), 1);
}

struct ShadowVaryings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
};

[shader("vertex")]
ShadowVaryings vs_shadow(Vertex v)
{
    ShadowVaryings o;
    o.position = mul(frame.shadow_view_proj, mul(push.model, float4(v.position, 1)));
    o.uv = v.uv;
    return o;
}

// Opaque models need only a position to cast a shadow.
[shader("vertex")]
float4 vs_shadow_opaque([[vk::location(0)]] float3 position) : SV_Position
{
    return mul(frame.shadow_view_proj, mul(push.model, float4(position, 1)));
}

// Does nothing, but keep it: without a fragment shader here the GPU hung repeatedly
// on Intel Meteor Lake with Mesa 26.3, though Vulkan allows it. Probably a driver
// bug; the cause was not proved.
[shader("fragment")]
void fs_shadow_opaque() {}

[shader("fragment")]
void fs_shadow_masked(ShadowVaryings v)
{
    if (base_color.Sample(v.uv).a * push.color.a < push.alpha_cutoff)
        discard;
}
