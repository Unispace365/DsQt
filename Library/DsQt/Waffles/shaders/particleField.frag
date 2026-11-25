#version 440

layout(location = 0) in vec2 sprite;
layout(location = 1) in vec4 particleColor;
layout(location = 2) in vec2 center;
layout(location = 3) in float haze;
layout(location = 0) out vec4 fragColor;

layout(binding = 1) uniform sampler2D palette;

void main() {
    if (particleColor.a <= 0.0) discard;
    if (haze < 0.0) {
        fragColor = texture(palette, sprite) * particleColor;
        return;
    }
    // Clip at the item boundary without a full-screen intermediate texture.
    if (any(lessThan(center, vec2(0.0))) || any(greaterThan(center, vec2(1.0)))) discard;
    float r2 = dot(sprite, sprite);
    float coverage = clamp(1.0 - smoothstep(.08, .42, r2) + .15 * exp(-r2 * 4.5), 0.0, 1.0) * (1.0 - smoothstep(.65, 1.0, r2));
    coverage = mix(coverage, .55 * exp(-r2 * 3.0) * (1.0 - smoothstep(.65, 1.0, r2)), haze);
    fragColor = particleColor * coverage;
}
