// Instanced quads. The CPU supplies an origin and two edge vectors per sprite,
// so billboards, ground decals and walls all share this one shader. Compiled together
// with a surface shader, which has shade().
import mist.surface;

struct Instance
{
    [[vk::location(0)]] float3 origin;
    [[vk::location(1)]] float3 right;
    [[vk::location(2)]] float3 up;
    [[vk::location(3)]] float4 uv;    // u0 v0 u1 v1
    [[vk::location(4)]] float4 color;
    [[vk::location(5)]] float3 pivot; // z: the Kind

    float3 world_at(float2 corner) { return origin + right * corner.x + up * corner.y; }
    float2 uv_at(float2 corner) { return float2(lerp(uv.x, uv.z, corner.x), lerp(uv.w, uv.y, corner.y)); }
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
    [[vk::location(1)]] float4 color;
    [[vk::location(2)]] float3 world;
    [[vk::location(3)]] float3 axis; // see Surface
    [[vk::location(4)]] nointerpolation float3 normal;
    [[vk::location(5)]] nointerpolation float kind;
};

[[vk::binding(0, 1)]] Sampler2D sprite_texture;

// SV_VulkanVertexID (not SV_VertexID) avoids needing shaderDrawParameters,
// which some mobile GPUs lack.
[shader("vertex")]
Varyings vs_main(Instance inst, uint vertex : SV_VulkanVertexID)
{
    float2 corner = float2(vertex & 1, vertex >> 1);
    float3 world = inst.world_at(corner);

    Varyings o;
    o.position = mul(frame.view_proj, float4(world, 1));
    o.uv = inst.uv_at(corner);
    o.color = inst.color;
    o.world = world;
    o.axis = inst.origin + inst.right * inst.pivot.x + inst.up * inst.pivot.y;
    o.axis.y += length(inst.up) * (corner.y - inst.pivot.y);
    o.normal = cross(inst.right, inst.up);
    // Sprites have no back: light the side that is seen.
    if (dot(o.normal, world - frame.eye.xyz) > 0)
        o.normal = -o.normal;
    o.kind = inst.pivot.z;
    return o;
}

float3 shade(Varyings v, float3 color)
{
    Surface s;
    s.color = color;
    s.position = v.world;
    s.normal = normalize(v.normal);
    s.uv = v.uv;
    s.pixel = v.position.xy;
    s.kind = Kind(int(v.kind));
    s.axis = v.axis;
    return shade(s);
}

// Opaque sprites with hard edges: writes depth, needs no sorting.
[shader("fragment")]
float4 fs_cutout(Varyings v) : SV_Target
{
    float4 c = sprite_texture.Sample(v.uv) * v.color;
    if (c.a < 0.5)
        discard;
    return float4(shade(v, c.rgb), 1);
}

// Soft sprites, drawn back to front after the opaque ones.
[shader("fragment")]
float4 fs_blend(Varyings v) : SV_Target
{
    float4 c = sprite_texture.Sample(v.uv) * v.color;
    return float4(shade(v, c.rgb), c.a);
}

struct ShadowVaryings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
    [[vk::location(1)]] float alpha;
};

[shader("vertex")]
ShadowVaryings vs_shadow(Instance inst, uint vertex : SV_VulkanVertexID)
{
    float2 corner = float2(vertex & 1, vertex >> 1);
    float3 world = inst.world_at(corner);

    ShadowVaryings o;
    o.position = mul(frame.shadow_view_proj, float4(world, 1));
    o.uv = inst.uv_at(corner);
    o.alpha = inst.color.a;
    return o;
}

[shader("fragment")]
void fs_shadow(ShadowVaryings v)
{
    if (sprite_texture.Sample(v.uv).a * v.alpha < 0.5)
        discard;
}
