// UE Material Custom node — Post Process domain
// Inputs:
 //   Intensity  (float)
 //   SceneColor (SceneTexture PostProcessInput0 → Color pin)
// Output Type: Float3 → Emissive Color
//
 // Version 1: pixel offset via .Fetch  (Intensity ≈ 3..10)

float r = SceneColor.Fetch(Intensity, 0).r;
float g = SceneColor.r;
float b = SceneColor.Fetch(-Intensity, 0).b;
return float3(r, g, b);

/*
 // Version 2: UV offset via SceneTextureLookup  (Intensity ≈ 0.005..0.05)
 // Uncomment this block and comment Version 1 if you prefer UV units.

float2 uv = GetViewportUV(Parameters);
float2 o = float2(Intensity, 0);
float r2 = SceneTextureLookup(uv + o, SceneColor.ID, false).r;
float g2 = SceneTextureLookup(uv,     SceneColor.ID, false).g;
float b2 = SceneTextureLookup(uv - o, SceneColor.ID, false).b;
return float3(r2, g2, b2);
*/
