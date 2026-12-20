#version 460

// Fullscreen triangle from gl_VertexIndex - no vertex/index buffer. The
// triangle is oversized so its screen-space footprint covers every pixel
// (the classic single-triangle-instead-of-a-quad trick). Depth is pinned to
// the far plane (z=w -> 1.0 after the divide): SkyboxPipeline's LEQUAL depth
// test then only lets the sky through pixels the opaque pass left untouched.
vec2 positions[3] = vec2[](
    vec2(-1.0, -1.0),
    vec2(3.0, -1.0),
    vec2(-1.0, 3.0)
);

layout(location = 0) out vec2 outNdc;

void main() {
    vec2 position = positions[gl_VertexIndex];
    outNdc = position;
    gl_Position = vec4(position, 1.0, 1.0);
}
