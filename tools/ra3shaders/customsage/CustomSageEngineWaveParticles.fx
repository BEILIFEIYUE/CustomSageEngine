//////////////////////////////////////////////////////////////////////////////
// CustomSageEngine: Red Alert 3's wave particles (OceanDisplacement.fx, RenderWaveParticles)
// drawn into the ocean's displacement texture.
//
// Red Alert 3 draws each wave particle as a point (a vertex: its start position,
// velocity, amplitude, creation time) and blurs the texture into the waves'
// shape. Vulkan points need a point size the converted shader does not write, so
// here the engine moves the particles itself (RA3Particles: the positions and the
// amplitudes as RenderWaveParticles computes them) and draws each as a quad of a
// texel or so, already in the texture's clip space. The amplitudes are added up as
// Red Alert 3 adds them (blended One + One); the engine has limited each particle's
// to 1 as RenderWaveParticles does (min(amplitude, 1)) and may give a quad the
// amplitude of several particles.
//
// Written for CustomSageEngine (GPL). Converted with tools/ra3shaders/fx2spirv.py
// together with Red Alert 3's shader headers (--include <the game's Shaders>).
//////////////////////////////////////////////////////////////////////////////

#include "Common.fxh"

// ----------------------------------------------------------------------------
struct VSOutput
{
	float4 Position : POSITION;
	float Amplitude : TEXCOORD0;
};

// ----------------------------------------------------------------------------
// Position: the corner in the displacement texture's clip space (x, y); Amplitude: the
// quad's (its particles', each at most 1)
VSOutput WaveVS(float4 Position : POSITION, float4 Amplitude : TEXCOORD0)
{
	VSOutput Out;
	Out.Position = float4(Position.xy, 0, 1);
	Out.Amplitude = Amplitude.x;
	return Out;
}

// ----------------------------------------------------------------------------
float4 WavePS(VSOutput In) : COLOR
{
	return float4(In.Amplitude, In.Amplitude, In.Amplitude, 0);
}

// ----------------------------------------------------------------------------
technique Default
{
	pass P0
	{
		VertexShader = compile vs_3_0 WaveVS();
		PixelShader = compile ps_3_0 WavePS();
		ZEnable = false;
		ZWriteEnable = false;
		CullMode = None;
		AlphaTestEnable = false;
		AlphaBlendEnable = true;
		SrcBlend = One;
		DestBlend = One;
	}
}
