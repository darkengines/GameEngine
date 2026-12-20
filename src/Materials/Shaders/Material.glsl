struct Material {
    vec4 albedo;
    vec4 ambientColor;
    vec4 diffuseColor;
    vec4 specularColor;

    bool hasBaseColorTexture;
    bool hasAmbientColorTexture;
    bool hasDiffuseColorTexture;
    bool hasSpecularColorTexture;
    bool hasNormalMap;
    bool hasMetallicRoughnessTexture;
	bool hasMetallicTexture;
	bool hasRoughnessTexture;

    uint baseColorTextureIndex;
    uint ambientColorTextureIndex;
    uint diffuseColorTextureIndex;
    uint specularColorTextureIndex;
    uint normalMapIndex;
    uint metallicRoughnessTextureIndex;
	uint metallicTextureIndex;
	uint roughnessTextureIndex;

    // 0 none, 1 world-space checker, 2 object-space checker.
    uint proceduralPattern;
    float patternScale;
    uint padding0;
    uint padding1;

    // UV transform - mirrors Models::Material exactly (std430: vec2 pairs are
    // 8-byte aligned at offset 144, struct padded back up to a 16-multiple).
    vec2 uvOffset;
    vec2 uvScale;
    float uvRotation;
    // 0 repeat, 1 no-repeat (outside [0,1] -> untextured), 2 mirrored repeat.
    uint uvWrap;
    uint padding2;
    uint padding3;

    // Scan-quality PBR maps - mirrors Models::Material (208 bytes total;
    // bool is 4 bytes in std430, same as the C++ side's uint32_t).
    bool hasAmbientOcclusionMap;
    bool hasDisplacementMap;
    uint ambientOcclusionMapIndex;
    uint displacementMapIndex;
    float displacementScale;
    uint padding4;
    uint padding5;
    uint padding6;
};

// Applies the material's UV transform: scale (zoom), then rotation around the
// UV origin, then offset. Returns the transformed coordinates; call
// materialUvInside() to honour the no-repeat wrap mode.
vec2 materialUv(vec2 uv, Material material) {
    uv *= material.uvScale;
    float uvCos = cos(material.uvRotation);
    float uvSin = sin(material.uvRotation);
    uv = mat2(uvCos, uvSin, -uvSin, uvCos) * uv;
    uv += material.uvOffset;
    if (material.uvWrap == 2u) {
        // Mirrored repeat, computed here rather than via sampler state (the
        // shared bindless samplers are created with plain repeat).
        vec2 tile = mod(uv, 2.0);
        uv = 1.0 - abs(tile - 1.0);
    }
    return uv;
}

// no-repeat: whether the transformed UV still lands inside the single tile.
// Always true for the repeating modes.
bool materialUvInside(vec2 uv, Material material) {
    if (material.uvWrap != 1u)
        return true;
    return uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0;
}