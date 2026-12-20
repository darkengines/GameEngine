#version 460
#extension GL_EXT_nonuniform_qualifier: enable

const float PI = 3.14159265359;

#include "MeshDraw.glsl"
#include "MeshVertex.glsl"
#include "Mesh.glsl"

#include "../../Graphics/Shaders/StoreItemLocation.glsl"
#include "../../Graphics/Shaders/Global.glsl"
#include "../../Materials/shaders/Material.glsl"
#include "../../Spatials/shaders/Spatial.glsl"
#include "../../Nodes/shaders/Node.glsl"
#include "../../Cameras/shaders/Camera.glsl"
#include "../../Lights/Shaders/Light.glsl"
#include "../../Lights/Shaders/PointLight.glsl"
#include "../../Lights/Shaders/DirectionalLight.glsl"
#include "../../Lights/Shaders/Spotlight.glsl"
#include "../../Lights/Shaders/Lights.glsl"
#include "../../Lights/Shaders/LightPerspective.glsl"

layout (set = 0, binding = 0) uniform sampler2D textures[];
// Aliases the same descriptors: entry 0 (the shadow atlas) carries a
// comparison sampler, so sampling it through this view performs hardware PCF.
layout (set = 0, binding = 0) uniform sampler2DShadow shadowTextures[];
layout (set = 1, binding = 0) readonly buffer drawLayout {
    MeshDraw[] meshDraws;
} meshDrawBuffer[];
layout(set = 2, binding = 0) uniform globalLayout {
    Global global;
} globalBuffer;
layout (set = 3, binding = 0) readonly buffer materialLayout {
    Material[] materials;
} materialBuffer[];
layout (set = 3, binding = 0) readonly buffer meshLayout {
    Mesh[] meshes;
} meshBuffer[];
layout (set = 3, binding = 0) readonly buffer spatialLayout {
    Spatial[] spatials;
} spatialBuffer[];
layout (set = 3, binding = 0) readonly buffer nodeLayout {
    Node[] nodes;
} nodeBuffer[];
layout (set = 3, binding = 0) readonly buffer cameraLayout {
    Camera[] cameras;
} cameraBuffer[];
layout (std430, set = 3, binding = 0) readonly buffer lightLayout {
    Light[] lights;
} lightBuffer[];
layout (std430, set = 3, binding = 0) readonly buffer pointLightLayout {
    PointLight[] pointLights;
} pointLightBuffer[];
layout (set = 3, binding = 0) readonly buffer directionalLightLayout {
    DirectionalLight[] directionalLights;
} directionalLightBuffer[];
layout (std430, set = 3, binding = 0) readonly buffer spotlightLayout {
    Spotlight[] spotlights;
} spotlightBuffer[];
layout (std430, set = 3, binding = 0) readonly buffer lightPerspectiveLayout {
    LightPerspective[] lightPerspectives;
} lightPerspectiveBuffer[];

layout(location = 0) in MeshVertex point;
layout(location = 10) flat in StoreItemLocation drawItemLocation;

layout(location = 0) out vec4 outColor;

vec3 sampleOffsetDirections[20] = vec3[]
(
vec3(1, 1, 1), vec3(1, -1, 1), vec3(-1, -1, 1), vec3(-1, 1, 1),
vec3(1, 1, -1), vec3(1, -1, -1), vec3(-1, -1, -1), vec3(-1, 1, -1),
vec3(1, 1, 0), vec3(1, -1, 0), vec3(-1, -1, 0), vec3(-1, 1, 0),
vec3(1, 0, 1), vec3(-1, 0, 1), vec3(1, 0, -1), vec3(-1, 0, -1),
vec3(0, 1, 1), vec3(0, -1, 1), vec3(0, -1, -1), vec3(0, 1, -1)
);

float shadowStrength = 0.8;

// One texel of the 8192 shadow atlas. Sampling is always clamped this far
// inside the tile: the hardware 2x2 PCF footprint would otherwise read the
// neighbouring tile at tile borders (another light's depths - visible as a
// projected seam at cube-face / cascade boundaries).
const float atlasTexel = 1.0 / 8192.0;
const float atlasInset = 1.5 * atlasTexel;

float delinearize_depth(float d, float zNear, float zFar)
{
    return d * (zFar - zNear) + zNear;
}

// Returns the hardware-filtered lit factor (1 = fully lit) for the given
// light-space direction, comparing against referenceDistance (world units).
float sampleCube(vec3 lightToNode, float referenceDistance, PointLight pointLight) {
    LightPerspective lightPerspective;
    vec3 lightToNodeMagnitude = abs(lightToNode);
    vec4 shadowMapRect;
    vec2 shadowMapUv;

    if (lightToNodeMagnitude.x > lightToNodeMagnitude.y && lightToNodeMagnitude.x > lightToNodeMagnitude.z) {
        if (lightToNode.x < 0) {
            lightPerspective = lightPerspectiveBuffer[pointLight.leftLightPerspectiveStoreItemLocation.storeIndex]
            .lightPerspectives[pointLight.leftLightPerspectiveStoreItemLocation.itemIndex];
            shadowMapRect = lightPerspective.shadowMapRect;
            shadowMapUv.x = ((-lightToNode.z / lightToNodeMagnitude.x) + 1) * 0.5f;
            shadowMapUv.y = ((-lightToNode.y / lightToNodeMagnitude.x) + 1) * 0.5f;
        } else {
            lightPerspective = lightPerspectiveBuffer[pointLight.rightLightPerspectiveStoreItemLocation.storeIndex]
            .lightPerspectives[pointLight.rightLightPerspectiveStoreItemLocation.itemIndex];
            shadowMapRect = lightPerspective.shadowMapRect;
            shadowMapUv.x = ((lightToNode.z / lightToNodeMagnitude.x) + 1) * 0.5f;
            shadowMapUv.y = ((-lightToNode.y / lightToNodeMagnitude.x) + 1) * 0.5f;
        }
    } else {
        if (lightToNodeMagnitude.y > lightToNodeMagnitude.z) {
            if (lightToNode.y < 0) {
                lightPerspective = lightPerspectiveBuffer[pointLight.downLightPerspectiveStoreItemLocation.storeIndex]
                .lightPerspectives[pointLight.downLightPerspectiveStoreItemLocation.itemIndex];
                shadowMapRect = lightPerspective.shadowMapRect;
                shadowMapUv.x = ((-lightToNode.x / lightToNodeMagnitude.y) + 1) * 0.5f;
                shadowMapUv.y = ((-lightToNode.z / lightToNodeMagnitude.y) + 1) * 0.5f;
            } else {
                lightPerspective = lightPerspectiveBuffer[pointLight.topLightPerspectiveStoreItemLocation.storeIndex]
                .lightPerspectives[pointLight.topLightPerspectiveStoreItemLocation.itemIndex];
                shadowMapRect = lightPerspective.shadowMapRect;
                shadowMapUv.x = ((-lightToNode.x / lightToNodeMagnitude.y) + 1) * 0.5f;
                shadowMapUv.y = ((lightToNode.z / lightToNodeMagnitude.y) + 1) * 0.5f;
            }
        } else {
            if (lightToNode.z < 0) {
                lightPerspective = lightPerspectiveBuffer[pointLight.backLightPerspectiveStoreItemLocation.storeIndex]
                .lightPerspectives[pointLight.backLightPerspectiveStoreItemLocation.itemIndex];
                shadowMapRect = lightPerspective.shadowMapRect;
                shadowMapUv.x = ((lightToNode.x / lightToNodeMagnitude.z) + 1) * 0.5f;
                shadowMapUv.y = ((-lightToNode.y / lightToNodeMagnitude.z) + 1) * 0.5f;
            } else {
                lightPerspective = lightPerspectiveBuffer[pointLight.frontLightPerspectiveStoreItemLocation.storeIndex]
                .lightPerspectives[pointLight.frontLightPerspectiveStoreItemLocation.itemIndex];
                shadowMapRect = lightPerspective.shadowMapRect;
                shadowMapUv.x = ((-lightToNode.x / lightToNodeMagnitude.z) + 1) * 0.5f;
                shadowMapUv.y = ((-lightToNode.y / lightToNodeMagnitude.z) + 1) * 0.5f;
            }
        }
    }
    shadowMapUv.x = shadowMapRect.x + clamp(shadowMapUv.x * shadowMapRect.z, atlasInset, shadowMapRect.z - atlasInset);
    shadowMapUv.y = shadowMapRect.y + clamp(shadowMapUv.y * shadowMapRect.w, atlasInset, shadowMapRect.w - atlasInset);

    float referenceDepth = clamp(
        (referenceDistance - lightPerspective.near) / (lightPerspective.far - lightPerspective.near), 0.0, 1.0);
    return texture(shadowTextures[0], vec3(shadowMapUv, referenceDepth));
}


float samplePointLightShadow(vec3 lightToNode, PointLight pointLight, vec3 normal, vec3 lightDirection) {
    int samples = 20;
    float shadow = 0.0;

    // One shadow-map texel covers ~2*d*tan(45)/1024 world units at distance d.
    float texelWorldSize = length(lightToNode) * (2.0 / 1024.0);
    // Normal-offset shadows: sample from a point pushed ~one texel off the
    // surface along its normal. Unlike a depth bias this stays geometrically
    // correct at grazing angles, so only a small constant cushion remains.
    // Kept small (rather than the flat 0.02 this used to be): stair-step
    // risers/treads are ~0.2-0.3m features, and a 2cm constant cushion was a
    // visible fraction of that, showing as a bright/dark line at every step
    // edge (a concave corner, where normal-offset itself does the least).
    lightToNode += normalize(normal) * texelWorldSize * 1.5;
    float d = length(lightToNode);
    float bias = 0.006 + texelWorldSize * 1.5;
    // Constant *angular* penumbra (~2 texels) so far surfaces get filtered too.
    float diskRadius = 0.003 * d;

    // Per-pixel jitter (interleaved gradient noise) decorrelates the fixed
    // tap pattern between neighbouring pixels.
    float noise = fract(52.9829189 * fract(0.06711056 * gl_FragCoord.x + 0.00583715 * gl_FragCoord.y));

    for (int i = 0; i < samples; ++i)
    {
        float radiusScale = 0.35 + 0.65 * fract(noise + float(i) * 0.618034);
        // Each tap is already a hardware-filtered comparison (2x2 PCF).
        float lit = sampleCube(lightToNode + sampleOffsetDirections[i] * diskRadius * radiusScale, d - bias, pointLight);
        shadow += 1.0 - lit;
    }
    shadow /= float(samples);

    return shadow * shadowStrength;
}

float sampleSpotlightShadow(
vec3 lightToNode,
Spotlight spotlight,
float diskRadius,
LightPerspective lightPerspective
) {
    float shadow = 0.0f;
    int samples  = 8;
    float uDenominator = cos(PI/2.0f - spotlight.outerConeAngle);
    float vDenominator = sin(spotlight.outerConeAngle);
    vec3 lightDirection = normalize(lightToNode);
    float fragmentLightDistance = length(lightToNode);

    for (int i = 0; i < samples; ++i)
    {
        vec3 sampleLightDirection = normalize(lightDirection + sampleOffsetDirections[i] * diskRadius);
        //float bias = max(0.1 * (1.0 - dot(point.normal.xyz, -sampleLightDirection)), 0.5);
        vec2 preShadowMapUv = (vec2(
        -dot(sampleLightDirection, cross(lightPerspective.absoluteFront.xyz, lightPerspective.absoluteUp.xyz)) / uDenominator,
        dot(sampleLightDirection, lightPerspective.absoluteUp.xyz) / vDenominator
        ) + 1.0f) / 2.0f;
        vec2 shadowMapUv;
        shadowMapUv.x = lightPerspective.shadowMapRect.x
            + clamp(preShadowMapUv.x * lightPerspective.shadowMapRect.z, atlasInset, lightPerspective.shadowMapRect.z - atlasInset);
        shadowMapUv.y = lightPerspective.shadowMapRect.y
            + clamp(preShadowMapUv.y * lightPerspective.shadowMapRect.w, atlasInset, lightPerspective.shadowMapRect.w - atlasInset);
        float referenceDepth = clamp(
        (fragmentLightDistance - 0.05 - lightPerspective.near) / (lightPerspective.far - lightPerspective.near), 0.0, 1.0);
        float lit = texture(shadowTextures[0], vec3(shadowMapUv, referenceDepth));
        shadow += 1.0 - lit;
    }
    shadow /= float(samples);

    return shadow;
}

// Filtered shadow for one cascade. border is 0 at the window center and
// reaches 1 at the acceptance limit; values >= 1 mean the fragment is not
// covered by this cascade and the returned shadow is meaningless.
float cascadeShadowSample(LightPerspective lightPerspective, vec3 worldPosition, vec3 normal, float noise, out float border) {
    // Ortho window width = 2 / m00; one texel of this cascade covers
    // orthoWidth / resolution world units (resolution = rect.z * atlas).
    float orthoWidth = 2.0 / lightPerspective.perspective[0][0];
    float texelWorldSize = orthoWidth / (lightPerspective.shadowMapRect.z * 8192.0);

    // Slope factor tan(theta) between the surface and the sun, capped: flat
    // sunlit faces keep the tiny constant bias below, while grazing faces
    // (stair risers with a low sun) scale their bias with the actual depth
    // gradient - a flat constant large enough for them would peter-pan every
    // step edge instead.
    vec3 unitNormal = normalize(normal);
    float nDotL = clamp(dot(unitNormal, -normalize(lightPerspective.absoluteFront.xyz)), 0.0, 1.0);
    float slopeScale = clamp(sqrt(max(1.0 - nDotL * nDotL, 0.0)) / max(nDotL, 0.15), 0.0, 4.0);

    // Normal-offset shadows: sample from a point pushed off the surface, one
    // extra texel per unit of slope (the offset must clear the texel row that
    // self-shadows at grazing incidence).
    vec3 samplePosition = worldPosition + unitNormal * texelWorldSize * (1.75 + slopeScale);
    vec4 clip = lightPerspective.perspective * (lightPerspective.view * vec4(samplePosition, 1.0));
    vec2 uv = clip.xy * 0.5 + 0.5;
    border = max(abs(uv.x - 0.5), abs(uv.y - 0.5)) / 0.48;
    if (clip.z <= 0.0 || clip.z >= 1.0)
        border = 2.0;
    if (border >= 1.0)
        return 0.0;

    // Constant *world-space* penumbra so the blur width does not jump when
    // crossing into a coarser cascade (a texel-based radius doubles there).
    const float penumbraWorld = 0.04;
    float penumbraUv = clamp((penumbraWorld / orthoWidth) * lightPerspective.shadowMapRect.z,
        1.0 * atlasTexel, 5.0 * atlasTexel);

    // Bias: small constant cushion + 2 texels + slope-scaled term. The slope
    // term must cover the depth spread of the whole PCF disk (a tap
    // penumbraWorld away on a grazing surface is penumbraWorld*tan(theta)
    // deeper in light space): without it every tap ring turns into an
    // alternating lit/shadowed band across the face.
    float depthRange = max(lightPerspective.far - lightPerspective.near, 0.001);
    float referenceDepth = clip.z
        - (0.012 + texelWorldSize * 2.0 + (penumbraWorld + texelWorldSize) * slopeScale) / depthRange;

    float shadow = 0.0;
    const int samples = 12;
    for (int i = 0; i < samples; ++i) {
        // Jittered spiral taps, each one a hardware-filtered 2x2 PCF comparison.
        float angle = 6.2831853 * fract(noise + float(i) * 0.618034);
        float radius = (0.25 + 0.75 * fract(noise * 7.13 + float(i) * 0.7548777)) * penumbraUv;
        vec2 offset = vec2(cos(angle), sin(angle)) * radius;
        vec2 sampleUv;
        sampleUv.x = lightPerspective.shadowMapRect.x
            + clamp(uv.x * lightPerspective.shadowMapRect.z + offset.x,
                atlasInset, lightPerspective.shadowMapRect.z - atlasInset);
        sampleUv.y = lightPerspective.shadowMapRect.y
            + clamp(uv.y * lightPerspective.shadowMapRect.w + offset.y,
                atlasInset, lightPerspective.shadowMapRect.w - atlasInset);
        shadow += 1.0 - texture(shadowTextures[0], vec3(sampleUv, referenceDepth));
    }
    return (shadow / float(samples)) * shadowStrength;
}

// Cascaded shadow maps. Map-based cascade selection: walk the cascades from
// tightest to widest and use the first one whose map contains the fragment.
// Each cascade is an ortho fit around a camera-frustum slice, refitted per
// frame on the CPU (bounding sphere + texel snapping), so the projection here
// is a single matrix multiply with w == 1. Near the window edge the result is
// blended with the next cascade: bias/offset/filter sizes differ per cascade,
// and an unblended switch shows as a bright seam wherever the cascade
// boundary crosses a shadow edge.
float sampleDirectionalLightShadow(DirectionalLight directionalLight, vec3 worldPosition, vec3 normal) {
    float noise = fract(52.9829189 * fract(0.06711056 * gl_FragCoord.x + 0.00583715 * gl_FragCoord.y));

    for (uint cascadeIndex = 0u; cascadeIndex < directionalLight.cascadeCount; cascadeIndex++) {
        StoreItemLocation cascadeLocation = directionalLight.cascadeStoreItemLocations[cascadeIndex];
        LightPerspective lightPerspective = lightPerspectiveBuffer[cascadeLocation.storeIndex]
        .lightPerspectives[cascadeLocation.itemIndex];

        float border;
        float shadow = cascadeShadowSample(lightPerspective, worldPosition, normal, noise, border);
        if (border >= 1.0)
            continue;

        float blend = smoothstep(0.7, 1.0, border);
        if (blend > 0.0 && cascadeIndex + 1u < directionalLight.cascadeCount) {
            StoreItemLocation nextLocation = directionalLight.cascadeStoreItemLocations[cascadeIndex + 1u];
            LightPerspective nextPerspective = lightPerspectiveBuffer[nextLocation.storeIndex]
            .lightPerspectives[nextLocation.itemIndex];
            float nextBorder;
            float nextShadow = cascadeShadowSample(nextPerspective, worldPosition, normal, noise, nextBorder);
            if (nextBorder < 1.0)
                shadow = mix(shadow, nextShadow, blend);
        }
        return shadow;
    }
    return 0.0;
}

vec3 quatRotateInverse(vec4 q, vec3 v) {
    vec3 u = -q.xyz;
    float s = q.w;
    return 2.0 * dot(u, v) * u + (s * s - dot(u, u)) * v + 2.0 * s * cross(u, v);
}

// Analytically antialiased 2D checker (Inigo Quilez's filtered checkers):
// integrates the square wave over the pixel footprint - no texture, no mips.
// The derivative clamp also keeps the spherical wrap line artifact-free.
float filteredChecker2(vec2 q) {
    vec2 w = min(fwidth(q), vec2(0.4)) + 0.001;
    vec2 i = 2.0 * (abs(fract((q - 0.5 * w) * 0.5) - 0.5) - abs(fract((q + 0.5 * w) * 0.5) - 0.5)) / w;
    return 0.5 - 0.5 * i.x * i.y;
}

// Triplanar plane selection: checker the two axes spanning the face (using
// the dominant normal axis). A full 3D checker degenerates to flat grey on
// faces lying exactly on a cell boundary (walls at integer coordinates).
vec2 triplanarCoords(vec3 p, vec3 n) {
    vec3 a = abs(n);
    if (a.x >= a.y && a.x >= a.z)
        return p.zy;
    if (a.y >= a.z)
        return p.xz;
    return p.xy;
}

// Latitude/longitude checker: cell boundaries follow the surface (a 3D
// checker's planar cells cut a sphere into circles). Cell counts derive
// from the scale, longitude count forced even so the wrap is continuous.
float sphericalChecker(vec3 localPosition, float cellScale) {
    vec3 direction = normalize(localPosition);
    float cells = max(1.0, floor(3.14159265 / cellScale + 0.5));
    vec2 q = vec2((atan(direction.z, direction.x) / 6.28318531 + 0.5) * 2.0 * cells,
        (acos(clamp(direction.y, -1.0, 1.0)) / 3.14159265) * cells);
    return filteredChecker2(q);
}

// Parallax occlusion mapping: marches the height field along the tangent-
// space view direction until the ray dips below the surface, then refines by
// one linear interpolation between the last two taps. Height convention:
// white = high (ambientCG displacement maps), so depth = 1 - height.
vec2 parallaxOcclusionMapping(vec2 uv, vec3 viewDirectionTangent, Material material) {
    const int stepCount = 24;
    float layerDepth = 1.0 / float(stepCount);
    // Clamp the z (grazing angles would stretch the offset to infinity).
    vec2 slope = (viewDirectionTangent.xy / max(viewDirectionTangent.z, 0.25)) * material.displacementScale;
    vec2 deltaUv = slope / float(stepCount);

    vec2 currentUv = uv;
    float currentLayerDepth = 0.0;
    float surfaceDepth = 1.0 - texture(textures[material.displacementMapIndex], currentUv).r;
    for (int i = 0; i < stepCount; i++) {
        if (currentLayerDepth >= surfaceDepth)
            break;
        currentUv -= deltaUv;
        surfaceDepth = 1.0 - texture(textures[material.displacementMapIndex], currentUv).r;
        currentLayerDepth += layerDepth;
    }
    vec2 previousUv = currentUv + deltaUv;
    float depthAfter = surfaceDepth - currentLayerDepth;
    float depthBefore = (1.0 - texture(textures[material.displacementMapIndex], previousUv).r) -
        (currentLayerDepth - layerDepth);
    float weight = clamp(depthAfter / max(depthAfter - depthBefore, 1e-5), 0.0, 1.0);
    return mix(currentUv, previousUv, weight);
}

vec3 hashFloatToRgb(float value) {
    // Create pseudo-random values using sin() and fract() functions.
    // Multiplying by large constants helps in generating randomness.
    float x = fract(sin(value * 12.9898) * 43758.5453);
    float y = fract(sin(value * 78.233) * 43758.5453);
    float z = fract(sin(value * 93.233) * 43758.5453);

    // Construct an RGB color from the random values
    return vec3(x, y, z);
}

void main() {

    MeshDraw draw = meshDrawBuffer[drawItemLocation.storeIndex].meshDraws[drawItemLocation.itemIndex];
    Mesh mesh = meshBuffer[draw.meshItemLocation.storeIndex].meshes[draw.meshItemLocation.itemIndex];
    Node node = nodeBuffer[draw.nodeItemLocation.storeIndex].nodes[draw.nodeItemLocation.itemIndex];
    Material material = materialBuffer[draw.materialItemLocation.storeIndex].materials[draw.materialItemLocation.itemIndex];

    if (globalBuffer.global.renderStyle == uv_style) {
        outColor = vec4(point.texCoord.x, point.texCoord.y, 0, 1);
        return;
    }

    if (globalBuffer.global.renderStyle == material_style) {
        outColor = vec4(hashFloatToRgb(draw.materialItemLocation.itemIndex), 1.f);
        return;
    }
    Spatial spatial = spatialBuffer[node.spatialItemLocation.storeIndex].spatials[node.spatialItemLocation.itemIndex];
    Camera camera = cameraBuffer[draw.cameraItemLocation.storeIndex].cameras[draw.cameraItemLocation.itemIndex];
    Spatial cameraAbsoluteSpatial = spatialBuffer[camera.spatialItemLocation.storeIndex].spatials[camera.spatialItemLocation.itemIndex];

    // Material UV transform (editor texture-alignment tool): every texture
    // lookup of this material shares the same transformed coordinates, and
    // no-repeat mode drops the texture contribution outside the single tile.
    vec2 materialTexCoord = materialUv(point.texCoord, material);

    vec3 viewDirection = normalize(cameraAbsoluteSpatial.position.xyz - point.position.xyz);

    // Parallax occlusion mapping shifts every subsequent lookup of this
    // material by the height field, giving scanned surfaces their relief.
    if (material.hasDisplacementMap) {
        vec3 viewDirectionTangent = normalize(vec3(
            dot(point.tangent.xyz, viewDirection),
            dot(point.bitangent.xyz, viewDirection),
            dot(point.normal.xyz, viewDirection)));
        materialTexCoord = parallaxOcclusionMapping(materialTexCoord, viewDirectionTangent, material);
    }
    bool materialUvIsInside = materialUvInside(materialTexCoord, material);

    vec4 normal = point.normal;
    if (material.hasNormalMap && materialUvIsInside) {
        vec4 normalMap = vec4(texture(textures[material.normalMapIndex], materialTexCoord).xyz, 0) * 2.0f - 1.0;
        normal = vec4(normalize(mat3(point.TBN) * normalMap.xyz), 0);
    }

    if (globalBuffer.global.renderStyle == normal_style) {
        outColor = abs(normal);
        outColor.a = 1.0f;
        return;
    }

    float roughness = 0.0;
    float metallic = 0.0;

    if (material.hasMetallicTexture && materialUvIsInside) {
        metallic = texture(textures[material.metallicTextureIndex], materialTexCoord).r;
    }
    if (material.hasRoughnessTexture && materialUvIsInside) {
        roughness = texture(textures[material.roughnessTextureIndex], materialTexCoord).r;
    }
    if (material.hasMetallicRoughnessTexture && materialUvIsInside) {
        vec4 metallicRoughnessMap = vec4(texture(textures[material.metallicRoughnessTextureIndex], materialTexCoord).xyz, 0);
        roughness = metallicRoughnessMap.g;
        metallic = metallicRoughnessMap.b;
    }

    vec3 color = vec3(0, 0, 0);
    vec4 albedo = material.diffuseColor;
    if (material.hasDiffuseColorTexture && materialUvIsInside) {
        // glTF-style: texture modulated by the material color factor. Guard
        // against loaded materials with a black diffuse color (would erase
        // the texture entirely).
        vec4 tint = material.diffuseColor;
        if (dot(tint.rgb, vec3(1.0)) < 0.001) {
            tint = vec4(1.0);
        }
        albedo = texture(textures[material.diffuseColorTextureIndex], materialTexCoord) * tint;
    }

    // Baked ambient occlusion as contact shadowing: this renderer has no
    // indirect/ambient term for AO to attenuate physically, so folding it
    // into the albedo is the honest approximation that keeps scanned
    // materials' crevice depth.
    if (material.hasAmbientOcclusionMap && materialUvIsInside) {
        albedo.rgb *= texture(textures[material.ambientOcclusionMapIndex], materialTexCoord).r;
    }

    if (material.proceduralPattern != 0u) {
        float cellScale = max(material.patternScale, 0.0001);
        float checker;
        if (material.proceduralPattern == 1u) {
            // World space: continuous and aligned across the whole level.
            checker = filteredChecker2(triplanarCoords(point.position.xyz, point.normal.xyz) / cellScale);
        } else {
            // Object space: rotates with the object.
            vec3 relative = point.position.xyz - spatial.position.xyz;
            vec3 localPosition = quatRotateInverse(spatial.rotation, relative);
            localPosition /= max(abs(spatial.scale.xyz), vec3(0.0001));
            if (material.proceduralPattern == 2u) {
                vec3 localNormal = quatRotateInverse(spatial.rotation, point.normal.xyz);
                checker = filteredChecker2(triplanarCoords(localPosition, localNormal) / cellScale);
            } else {
                // Spherical lat/long cells for curved surfaces.
                checker = sphericalChecker(localPosition, cellScale);
            }
        }
        albedo.rgb *= mix(0.62, 1.0, checker);
    }

    if (globalBuffer.global.renderStyle == albedo_style) {
        outColor = albedo;
        return;
    }

    for (uint pointLightIndex = 0;pointLightIndex < globalBuffer.global.pointLightCount; pointLightIndex++) {
        PointLight pointLight = pointLightBuffer[globalBuffer.global.pointLightArrayIndex].pointLights[pointLightIndex];
        Light light = lightBuffer[pointLight.lightStoreItemLocation.storeIndex].lights[pointLight.lightStoreItemLocation.itemIndex];
        Spatial pointLightSpatial = spatialBuffer[pointLight.spatialStoreItemLocation.storeIndex].spatials[pointLight.spatialStoreItemLocation.itemIndex];

        vec3 lightPosition = pointLightSpatial.position.xyz;
        float fragmentLightDistance = distance(lightPosition, point.position.xyz);
        vec3 lightDirection = normalize(lightPosition - point.position.xyz);
        float attenuation = 1.0 / (pointLight.constantAttenuation + pointLight.linearAttenuation * fragmentLightDistance + pointLight.quadraticAttenuation * fragmentLightDistance * fragmentLightDistance);

        vec3 lightToNode = point.position.xyz - lightPosition;
        float shadow = samplePointLightShadow(lightToNode, pointLight, normal.xyz, lightDirection);
        float shadowFactor = 1.0f - shadow;

        color += computeMetallicColor(
        albedo.rgb,
        roughness,
        metallic,
        normal.xyz,
        light.diffuseColor.rgb,
        lightDirection.xyz,
        attenuation,
        viewDirection.xyz
        ) * shadowFactor;
    }

    for (uint directionalLightIndex = 0;directionalLightIndex < globalBuffer.global.directionalLightCount; directionalLightIndex++) {
        DirectionalLight directionalLight = directionalLightBuffer[globalBuffer.global.directionalLightArrayIndex].directionalLights[directionalLightIndex];
        Light light = lightBuffer[directionalLight.lightStoreItemLocation.storeIndex].lights[directionalLight.lightStoreItemLocation.itemIndex];

        vec3 lightOrientation = vec3(0.0, -1.0, 0.0);
        float shadow = 0.0;
        if (directionalLight.cascadeCount > 0u) {
            StoreItemLocation cascade0Location = directionalLight.cascadeStoreItemLocations[0];
            lightOrientation = normalize(
            lightPerspectiveBuffer[cascade0Location.storeIndex].lightPerspectives[cascade0Location.itemIndex].absoluteFront.xyz);
            shadow = sampleDirectionalLightShadow(directionalLight, point.position.xyz, normal.xyz);
        }

        color += computeMetallicColor(albedo.rgb, roughness, metallic, normal.xyz, light.diffuseColor.rgb, -lightOrientation, 1, viewDirection.xyz) * (1.0 - shadow);
    }

    for (uint spotlightIndex = 0;spotlightIndex < globalBuffer.global.spotlightCount; spotlightIndex++) {
        Spotlight spotlight = spotlightBuffer[globalBuffer.global.spotlightArrayIndex].spotlights[spotlightIndex];
        Light light = lightBuffer[spotlight.lightStoreItemLocation.storeIndex].lights[spotlight.lightStoreItemLocation.itemIndex];
        Spatial spotlightSpatial = spatialBuffer[spotlight.spatialStoreItemLocation.storeIndex].spatials[spotlight.spatialStoreItemLocation.itemIndex];
        LightPerspective lightPerspective = lightPerspectiveBuffer[spotlight.lightPerspectiveStoreItemLocation.storeIndex].lightPerspectives[spotlight.lightPerspectiveStoreItemLocation.itemIndex];

        vec3 lightPosition = spotlightSpatial.position.xyz;
        vec3 lightOrientation = normalize(lightPerspective.absoluteFront).xyz;
        vec3 lightToNode = lightPosition - point.position.xyz;
        vec3 lightDirection = normalize(lightToNode);

        float orientationDotDirection = -dot(lightOrientation, lightDirection);
        if (orientationDotDirection > cos(spotlight.outerConeAngle)) {
            float attenuation = 1;
            if (orientationDotDirection <= cos(spotlight.innerConeAngle)) {
                attenuation = 1 - (acos(orientationDotDirection) - spotlight.innerConeAngle) / (spotlight.outerConeAngle - spotlight.innerConeAngle);
            }

            float fragmentLightDistance = distance(lightPosition, point.position.xyz);
            attenuation *= 1.0 / (spotlight.constantAttenuation + spotlight.linearAttenuation * fragmentLightDistance + spotlight.quadraticAttenuation * fragmentLightDistance * fragmentLightDistance);

            float shadow = sampleSpotlightShadow(
            lightToNode,
            spotlight,
            0.001,
            lightPerspective
            );

            float shadowFactor = 1.0f - shadow;

            color += computeMetallicColor(albedo.rgb, roughness, metallic, normal.xyz, light.diffuseColor.rgb, lightDirection.xyz, attenuation, viewDirection.xyz) * shadowFactor;
        }
    }

    //    if (albedo.a < 0.33f) {
    //        discard;
    //    }
    //outColor = albedo;
    float exposure = 1;
    const float gamma = 1;
    color = vec3(1.0) - exp(-color * exposure);
    outColor = vec4(pow(color, vec3(1/gamma)), albedo.a);
    //outColor = vec4(color, albedo.a);
}