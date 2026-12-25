// The 2D overlay: rectangles with rounded corners, images and glyphs, placed in pixels.
struct Instance
{
    [[vk::location(0)]] float2 center;
    [[vk::location(1)]] float2 half_size;
    [[vk::location(2)]] float4 uv;    // u0 v0 u1 v1
    [[vk::location(3)]] float4 color;
    [[vk::location(4)]] float2 axis;  // cosine and sine of the rotation
    [[vk::location(5)]] float2 shape; // radius of the corners, width of the border (0: filled)
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
    [[vk::location(1)]] float2 local; // pixels from the centre
    [[vk::location(2)]] nointerpolation float4 color;
    [[vk::location(3)]] nointerpolation float4 uv_range; // least u v, most u v
    [[vk::location(4)]] nointerpolation float2 half_size;
    [[vk::location(5)]] nointerpolation float2 shape;
};

struct Push
{
    float2 to_clip; // 2 / size of the window
};

[[vk::push_constant]] ConstantBuffer<Push> push;
[[vk::binding(0, 0)]] Sampler2D image;

[shader("vertex")]
Varyings vs_main(Instance inst, uint vertex : SV_VulkanVertexID)
{
    float2 corner = float2(vertex & 1, vertex >> 1) * 2 - 1;
    Varyings o;
    o.local = corner * (inst.half_size + 1); // a pixel more, for soft edges
    float2 turned = float2(o.local.x * inst.axis.x - o.local.y * inst.axis.y,
                           o.local.x * inst.axis.y + o.local.y * inst.axis.x);
    o.position = float4((inst.center + turned) * push.to_clip - 1, 0, 1);
    o.uv = lerp(inst.uv.xy, inst.uv.zw, o.local / inst.half_size * 0.5 + 0.5);
    o.color = inst.color;
    o.uv_range = float4(min(inst.uv.xy, inst.uv.zw), max(inst.uv.xy, inst.uv.zw));
    o.half_size = inst.half_size;
    o.shape = inst.shape;
    return o;
}

[shader("fragment")]
float4 fs_main(Varyings v) : SV_Target
{
    // Distance to the edge of the rounded rectangle, below 0 inside.
    float2 q = abs(v.local) - v.half_size + v.shape.x;
    float edge = min(max(q.x, q.y), 0) + length(max(q, 0)) - v.shape.x;
    float cover = saturate(0.5 - edge);
    if (v.shape.y > 0)
        cover -= saturate(0.5 - edge - v.shape.y);
    float4 c = image.SampleLevel(clamp(v.uv, v.uv_range.xy, v.uv_range.zw), 0) * v.color;
    return float4(c.rgb, c.a * cover);
}
