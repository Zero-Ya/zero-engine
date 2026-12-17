// ----------------------------------------------------------------------------
// Data Structures
// ----------------------------------------------------------------------------

struct DirectionalLight {
    float3 direction;
    float  intensity;
    float3 color;
    float  padding;
};

struct CameraData {
    float4x4 model;
    float4x4 view;
    float4x4 proj;
};

struct SceneUniformData {
    CameraData       camera;
    DirectionalLight sunLight;
    float4           cameraPos;
    float4x4         lightViewProj;
};

struct MaterialData {
    float4 baseColorFactor;
    float3 emissiveFactor;
    float  metallicFactor;
    float  roughnessFactor;
    float  alphaCutoff;
    
    uint   albedoTextureIndex;
    uint   normalTextureIndex;
    uint   roughnessTextureIndex;
    uint   emissiveTextureIndex;
    uint   samplerIndex;
    uint   flags;
    
    uint2  padding;
};

struct MeshPushConstants {
    float4x4 modelMatrix;
    uint   albedoTextureIndex;
    uint   normalTextureIndex;
    uint   roughnessTextureIndex;
    uint   samplerIndex;
};

struct ShadowMapData {
    uint   textureIndex;
    uint   samplerIndex;
};

struct PushConstants {
    MeshPushConstants meshConstants;
    ShadowMapData shadowMapData;
};



// ----------------------------------------------------------------------------
// Resource Bindings
// ----------------------------------------------------------------------------

// Set 0: Global bindless textures, samplers, material SSBO and comparison samplers
[[vk::binding(0, 0)]] Texture2D        g_Textures[];
[[vk::binding(1, 0)]] SamplerState     g_Samplers[];
[[vk::binding(2, 0)]] StructuredBuffer<MaterialData> g_Materials;
[[vk::binding(3, 0)]] SamplerComparisonState g_ShadowSamplers[];

// Set 1: Per-frame / Scene data
[[vk::binding(0, 1)]] ConstantBuffer<SceneUniformData> scene;

// Push Constants
[[vk::push_constant]]
PushConstants g_Push;



[SpecializationConstant] const int enablePCF = 1;

#define ambient 0.1



// ----------------------------------------------------------------------------
// Vertex Input / Output
// ----------------------------------------------------------------------------

struct VSInput {
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float3 normal   : NORMAL;
    [[vk::location(2)]] float2 uv       : TEXCOORD0;
};

struct VSOutput {
    float4 position : SV_Position;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
    float3 fragPos;
    float4 lightSpacePos : TEXCOORD1;
};



// Utility functions

float textureProj(float4 shadowCoord, float2 off, uint textureIndex, uint samplerIndex) {
    float shadow = 1.0;
    
    shadowCoord.xy = shadowCoord.xy * 0.5f + 0.5f;
    shadowCoord.y = 1.0f - shadowCoord.y; // Vulkan Y-inversion

    // Check if within the light's clip space depth range
    if (shadowCoord.z > -1.0 && shadowCoord.z < 1.0) {
        // Substitute Sascha's sampler with your engine's bindless array lookup!
        float dist = g_Textures[textureIndex].Sample(g_Samplers[samplerIndex], shadowCoord.xy + off).r;

        // Manual depth comparison (dist vs current depth)
        if (shadowCoord.w > 0.0 && dist < shadowCoord.z) {
            shadow = ambient; // Ambient shadow floor
        }
    }
    return shadow;
}

float filterPCF(float4 sc, uint textureIndex, uint samplerIndex) {
    int2 texDim;

    g_Textures[textureIndex].GetDimensions(texDim.x, texDim.y);

	float scale = 2.5;
	float dx = scale * 1.0 / float(texDim.x);
	float dy = scale * 1.0 / float(texDim.y);

	float shadowFactor = 0.0;
	int count = 0;
	int range = 1;

	for (int x = -range; x <= range; x++) {
		for (int y = -range; y <= range; y++) {
			shadowFactor += textureProj(sc, float2(dx*x, dy*y), textureIndex, samplerIndex);
			count++;
		}

	}
	return shadowFactor / count;
}

// ----------------------------------------------------------------------------
// Vertex Shader
// ----------------------------------------------------------------------------

[shader("vertex")]
VSOutput vertMain(VSInput input) {
    VSOutput output;
    
    float4 worldPos = mul(g_Push.meshConstants.modelMatrix, float4(input.position, 1.0));
    float4 viewPos  = mul(scene.camera.view, worldPos);
    output.position = mul(scene.camera.proj, viewPos);
    output.normal = mul((float3x3)g_Push.meshConstants.modelMatrix, input.normal);
    output.uv = input.uv;

    output.fragPos = worldPos.xyz;

    // Transform world position into light clip space using the light's view-projection matrix
    output.lightSpacePos = mul(scene.lightViewProj, worldPos);

    return output;
}



// ----------------------------------------------------------------------------
// Fragment Shader
// ----------------------------------------------------------------------------

[shader("fragment")]
float4 fragMain(VSOutput input) : SV_Target {
    uint albedoTextureIndex = g_Push.meshConstants.albedoTextureIndex;
    uint samplerIndex       = g_Push.meshConstants.samplerIndex;

    float4 albedoTexture = g_Textures[albedoTextureIndex].Sample(g_Samplers[samplerIndex], input.uv);
    if (albedoTexture.a < 0.5) discard;

    uint shadowTextureIndex = g_Push.shadowMapData.textureIndex;
    uint shadowSamplerIndex = g_Push.shadowMapData.samplerIndex;
    float shadow = (enablePCF == 1)
        ? filterPCF(input.lightSpacePos / input.lightSpacePos.w, shadowTextureIndex, shadowSamplerIndex)
        : textureProj(input.lightSpacePos / input.lightSpacePos.w, float2(0.0, 0.0), shadowTextureIndex, shadowSamplerIndex);

    float3 lightDir = normalize(-scene.sunLight.direction);
    float3 N = normalize(input.normal);
    float NdotL = max(dot(N, lightDir), ambient);

    float3 diffuse = albedoTexture.rgb * scene.sunLight.color * scene.sunLight.intensity;

    float3 finalColor = diffuse * shadow;
    //float3 finalColor = shadow;
    return float4(finalColor, albedoTexture.a);
}
