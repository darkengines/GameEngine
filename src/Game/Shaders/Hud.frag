#version 460

layout(location = 0) in vec2 localUv;
layout(location = 1) in vec4 color;
layout(location = 2) in float circle;

layout(location = 0) out vec4 outColor;

void main() {
    float alpha = color.a;
    if (circle > 0.5) {
        // Anti-aliased disc.
        float distanceToCenter = length(localUv);
        alpha *= 1.0 - smoothstep(0.75, 1.0, distanceToCenter);
        if (alpha < 0.01)
            discard;
    }
    outColor = vec4(color.rgb, alpha);
}
