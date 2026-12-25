// Instanced quads. The CPU supplies an origin and two edge vectors per sprite,
// so billboards, ground decals and walls all share this one shader.

struct Instance
{
    [[vk::location(0)]] float3 origin;
    [[vk::location(1)]] float3 right;
    [[vk::location(2)]] float3 up;
    [[vk::location(3)]] float4 uv;    // u0 v0 u1 v1
    [[vk::location(4)]] float4 color;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
    [[vk::location(1)]] float4 color;
};

struct Push
{
    float4x4 view_proj;
};

[[vk::push_constant]] ConstantBuffer<Push> push;
[[vk::binding(0, 0)]] Sampler2D sprite_texture;

// SV_VulkanVertexID (not SV_VertexID) avoids needing shaderDrawParameters,
// which some mobile GPUs lack.
[shader("vertex")]
Varyings vs_main(Instance inst, uint vertex : SV_VulkanVertexID)
{
    float2 corner = float2(vertex & 1, vertex >> 1);
    float3 world = inst.origin + inst.right * corner.x + inst.up * corner.y;

    Varyings o;
    o.position = mul(push.view_proj, float4(world, 1));
    o.uv = float2(lerp(inst.uv.x, inst.uv.z, corner.x), lerp(inst.uv.w, inst.uv.y, corner.y));
    o.color = inst.color;
    return o;
}

// Opaque sprites with hard edges: writes depth, needs no sorting.
[shader("fragment")]
float4 fs_cutout(Varyings v) : SV_Target
{
    float4 c = sprite_texture.Sample(v.uv) * v.color;
    if (c.a < 0.5)
        discard;
    return float4(c.rgb, 1);
}

// Soft sprites, drawn back to front after the opaque ones.
[shader("fragment")]
float4 fs_blend(Varyings v) : SV_Target
{
    return sprite_texture.Sample(v.uv) * v.color;
}
