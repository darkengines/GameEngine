#version 460

// Screen-space HUD quad: geometry generated from gl_VertexIndex, placement
// and style from push constants. Coordinates are Vulkan NDC (y down).
layout(push_constant) uniform HudElementPc {
    vec2 center;
    vec2 halfSize;
    vec4 color;
    float circle;
} element;

layout(location = 0) out vec2 localUv;
layout(location = 1) out vec4 color;
layout(location = 2) out float circle;

vec2 corners[6] = vec2[](
    vec2(-1, -1), vec2(1, -1), vec2(1, 1),
    vec2(1, 1), vec2(-1, 1), vec2(-1, -1)
);

void main() {
    vec2 corner = corners[gl_VertexIndex];
    localUv = corner;
    color = element.color;
    circle = element.circle;
    gl_Position = vec4(element.center + corner * element.halfSize, 0.0, 1.0);
}
