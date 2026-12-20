#version 460
#extension GL_EXT_nonuniform_qualifier: enable

#include "../../Graphics/Shaders/StoreItemLocation.glsl"
#include "../../Graphics/Shaders/Global.glsl"
#include "../../Cameras/shaders/Camera.glsl"

// Dedicated single-image binding, sibling of the bindless sampler2D array at
// binding 0 (see DescriptorSetLayouts::CreateTextureDescriptorSetLayout) - a
// samplerCube is a different SPIR-V resource kind and cannot alias binding 0.
layout (set = 0, binding = 1) uniform samplerCube skybox;
layout (set = 1, binding = 0) uniform globalLayout {
    Global global;
} globalBuffer;
layout (set = 2, binding = 0) readonly buffer cameraLayout {
    Camera[] cameras;
} cameraBuffer[];

layout(location = 0) in vec2 inNdc;
layout(location = 0) out vec4 outColor;

void main() {
    Camera camera = cameraBuffer[globalBuffer.global.cameraStoreIndex].cameras[globalBuffer.global.cameraItemIndex];

    // Unproject the NDC pixel back to a view-space ray (any depth works here,
    // only the direction matters), then rotate it into world space. The
    // view matrix's rotation submatrix is orthonormal, so its transpose is
    // its inverse (world->view becomes view->world) - translation is
    // deliberately dropped: the skybox must rotate with the camera but never
    // translate with it.
    vec4 clip = vec4(inNdc, 1.0, 1.0);
    vec4 viewSpace = inverse(camera.perspective) * clip;
    viewSpace /= viewSpace.w;
    vec3 direction = normalize(transpose(mat3(camera.view)) * viewSpace.xyz);

    outColor = vec4(texture(skybox, direction).rgb, 1.0);
}
