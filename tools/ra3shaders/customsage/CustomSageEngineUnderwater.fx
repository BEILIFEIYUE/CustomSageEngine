//////////////////////////////////////////////////////////////////////////////
// CustomSageEngine: Red Alert 3's underwater look (UnderwaterDeferred.fx: the depth tint
// and the caustics of CommonUnderwater.fxh) drawn with the terrain's geometry.
//
// Red Alert 3 draws these as full-screen passes that rebuild the world position
// of each pixel from a linear depth texture. Here the terrain cells below the
// water are drawn a second time instead (the vertex format of RA3TerrainRender,
// Terrain.fx's TerrainTile): the same functions on the same world positions,
// with the vertex normal in place of the one rebuilt from depth derivatives.
//
// Written for CustomSageEngine (GPL). Converted with tools/ra3shaders/fx2spirv.py
// together with Red Alert 3's shader headers (--include <the game's Shaders>).
//////////////////////////////////////////////////////////////////////////////

#define SUPPORT_GLOBAL_LIGHTS 1

#include "Common.fxh"
#include "Gamma.fxh"
#include "CommonUnderwater.fxh"

// (ViewProjection, the camera, the lights: GlobalParameters.fxh through Common.fxh)
float Time : Time;

// ----------------------------------------------------------------------------
struct VSOutput
{
	float4 Position : POSITION;
	float3 WorldPosition : TEXCOORD0;
	float3 WorldNormal : TEXCOORD1;
};

// ----------------------------------------------------------------------------
// RA3TerrainRender's vertices: position (w: a blend weight), normal as
// (n + 1) * 100 in unsigned bytes (w: a blend weight); the texture coordinates
// are not needed here
VSOutput TerrainVS(float4 Position_BlendWeight1 : POSITION, float4 Normal_BlendWeight2 : NORMAL0)
{
	VSOutput Out;
	Out.Position = mul(float4(Position_BlendWeight1.xyz, 1), ViewProjection);
	Out.WorldPosition = Position_BlendWeight1.xyz;
	Out.WorldNormal = Normal_BlendWeight2.xyz / 100.0 - 1.0;
	return Out;
}

// ----------------------------------------------------------------------------
float4 TintPS(VSOutput In) : COLOR
{
	clip(WaterLevel - In.WorldPosition.z);
	return GetDepthLutValue(In.WorldPosition);
}

// ----------------------------------------------------------------------------
float4 CausticsPS(VSOutput In) : COLOR
{
	clip(WaterLevel - In.WorldPosition.z);
	float3 caustics = GetCausticsColor(In.WorldPosition, normalize(In.WorldNormal), DirectionalLight[0], Time, false);
	return float4(caustics, 1);
}

// ----------------------------------------------------------------------------
// the colour below the water times the depth colour (UnderwaterDeferred.fx, Tint)
technique Tint
{
	pass p0
	{
		VertexShader = compile vs_3_0 TerrainVS();
		PixelShader = compile ps_3_0 TintPS();

		ZEnable = true;
		ZFunc = LessEqual;
		ZWriteEnable = false;
		CullMode = CW;

		AlphaTestEnable = false;

		AlphaBlendEnable = true;
		SrcBlend = DestColor;
		DestBlend = Zero;
	}
}

// the caustics added on top (UnderwaterDeferred.fx, Caustics)
technique Caustics
{
	pass p0
	{
		VertexShader = compile vs_3_0 TerrainVS();
		PixelShader = compile ps_3_0 CausticsPS();

		ZEnable = true;
		ZFunc = LessEqual;
		ZWriteEnable = false;
		CullMode = CW;

		AlphaTestEnable = false;

		AlphaBlendEnable = true;
		SrcBlend = One;
		DestBlend = One;
	}
}
