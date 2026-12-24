// One triangle that covers the whole target, from the vertex number alone: FSR's passes draw it with no vertex buffer.
float4 main(uint vertex : SV_VertexID) : SV_Position
{
    float2 corner = float2((vertex << 1) & 2, vertex & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}
