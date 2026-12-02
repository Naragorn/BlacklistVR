// Writes an alpha of one over a whole render target (render/OpaqueAlpha.h).
// The colours are kept by the blend state's write mask, not here.
//
// Compiled by hand into OpaqueAlphaVs.h and OpaqueAlphaPs.h beside this
// file, which are what the plugin builds with (no shader compiler is needed
// to build it, on Windows or on Linux):
//
//   fxc /nologo /T vs_4_0 /E Vertex /Vn kOpaqueAlphaVs /Fh OpaqueAlphaVs.h OpaqueAlpha.hlsl
//   fxc /nologo /T ps_4_0 /E Pixel  /Vn kOpaqueAlphaPs /Fh OpaqueAlphaPs.h OpaqueAlpha.hlsl

// One triangle that covers the target, from the vertex's number alone:
// (-1, 1), (3, 1), (-1, -3).
float4 Vertex(uint id : SV_VertexID) : SV_Position {
	return float4(float((id << 1) & 2) * 2.0 - 1.0, 1.0 - float(id & 2) * 2.0, 0.0, 1.0);
}

float4 Pixel() : SV_Target {
	return float4(0.0, 0.0, 0.0, 1.0);
}
