// Covers the picture with one triangle. Compiled together with an effect shader, which
// has effect().
import mist.effect;

[shader("vertex")]
float4 vs_main(uint vertex : SV_VulkanVertexID) : SV_Position
{
    return float4(float2(vertex & 1, vertex >> 1) * 4 - 1, 0, 1);
}

[shader("fragment")]
float4 fs_main(float4 position : SV_Position) : SV_Target { return float4(effect(position.xy), 1); }
