#version 440

layout(location = 0) in vec2 position;
layout(location = 1) in vec4 seed;
layout(location = 2) in vec2 corner;
layout(location = 3) in vec4 lookupCoordinate; // immutable per-seed lookup UV
layout(location = 0) out vec2 sprite;
layout(location = 1) out vec4 particleColor;
layout(location = 2) out vec2 center;
layout(location = 3) out float haze;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 scene;      // width, height, motion time, particle size
    vec4 appearance; // brightness, palette phase, palette count, glyph pass
    vec4 swarm;      // depth strength, current scale
    vec4 formation;  // formation time, phase, dissolve time, release formation time
    vec4 textColor;
    vec4 solidFill;  // ordered start/end, enabled
} ubuf;
layout(binding = 1) uniform sampler2D palette;
layout(binding = 2) uniform sampler2D recruitmentLookup;
layout(binding = 3) uniform sampler2D recruitmentTargets;
float unpack24(vec3 value) {
    vec3 bytes = floor(value * 255.0 + .5);
    return dot(bytes, vec3(65536.0, 256.0, 1.0));
}
float targetValue(float index) {
    vec2 uv = vec2(mod(index, 1024.0) + .5, floor(index / 1024.0) + .5)
            / vec2(1024.0, ubuf.swarm.z);
    return unpack24(texture(recruitmentTargets, uv).rgb) / 16777215.0;
}

vec3 curl(vec3 p, float t) {
    return vec3(sin(p.y * 1.7 + t) + cos(p.z * 1.3 - t * .7),
                sin(p.z * 1.5 + t * .8) + cos(p.x * 1.6 + t * .6),
                sin(p.x * 1.4 - t * .9) + cos(p.y * 1.8 + t * .5));
}
vec4 paletteColor(float index) {
    return texture(palette, vec2((mod(index, ubuf.appearance.z) + .5) / ubuf.appearance.z, .5));
}
void main() {
    if (ubuf.appearance.w > .5) {
        sprite = corner; center = vec2(.5); haze = -1.0;
        particleColor = vec4(ubuf.appearance.x * ubuf.qt_Opacity);
        gl_Position = particleColor.a > 0.0 ? ubuf.qt_Matrix * vec4(position, 0.0, 1.0)
            : vec4(2.0, 2.0, 0.0, 1.0);
        return;
    }
    vec4 target = vec4(0.0, 0.0, -1.0, -1.0);
    if (ubuf.formation.y > .5 && ubuf.swarm.z > .5) {
        float slot = unpack24(texture(recruitmentLookup, lookupCoordinate.xy).rgb);
        if (slot > .5) {
            float index = slot * 4.0;
            target = vec4(targetValue(index), targetValue(index+1.0), targetValue(index+2.0), targetValue(index+3.0));
        }
    }
    float aspect = ubuf.scene.x / max(ubuf.scene.y, 1.0);
    float t = ubuf.scene.z * .5;
    vec3 material = vec3((position / ubuf.scene.xy - .5) / .9, seed.z);
    // Recycle a populated 3D domain continuously. Drift and warp share the
    // native clock's harmonic period, so a clock wrap preserves the scene.
    vec3 drift = vec3(.8, .5, .3) * t / 6.283185307
               + vec3(.20 * sin(t * .4), .14 * cos(t * .5), .12 * sin(t * .6));
    vec3 coordinate = fract(material * .5 + .5 + drift) * 2.0 - 1.0;
    float z = coordinate.z * 2.8;
    vec3 p = vec3(coordinate.xy * vec2(aspect, 1.0) * 4.65 * (1.0 - .14 * z), z);
    vec3 q = p / ubuf.swarm.y;
    // A continuous volume underlies the folds: no separate flock centres.
    p += .70 * curl(q * .8, t);
    p += .28 * curl(p * 1.8 / ubuf.swarm.y + vec3(1.7, 3.1, 2.4), t * .7);
    p += .05 * curl(p * 5.0 / ubuf.swarm.y, t * .9);

    float depth = clamp(p.z * ubuf.swarm.x, -5.5, 4.8);
    float perspective = 6.5 / (6.5 - depth);
    vec2 uv = .5 + p.xy * perspective / (vec2(aspect, 1.0) * 4.8);
    // Periodic material colours travel with the same deforming volume.
    float colourPhase = ubuf.appearance.y + .95 * sin(material.x * 3.141592654)
                      + .65 * cos(material.y * 3.141592654) + .15 * sin(material.z * 3.141592654);
    vec4 color = mix(paletteColor(floor(colourPhase)), paletteColor(floor(colourPhase) + 1.0),
                     smoothstep(0.0, 1.0, fract(colourPhase)));
    // Domain boundaries fade out before recycling; another populated section
    // continues flowing into view without a scene reset or particle pop.
    float recycleFade = (1.0 - smoothstep(.90, 1.0, max(abs(coordinate.x), abs(coordinate.y))))
                      * (1.0 - smoothstep(.82, 1.0, abs(coordinate.z)));
    haze = (1.0 - smoothstep(-4.5, 2.5, depth)) * .6;
    float distanceLight = mix(.45, 1.0, smoothstep(-4.5, 2.5, depth));
    float alpha = clamp(color.a * mix(.65, 1.0, seed.w) * distanceLight * recycleFade
                        * ubuf.appearance.x * ubuf.qt_Opacity, 0.0, 1.0);
    particleColor = vec4(color.rgb / max(color.a, .0001) * alpha, alpha);
    if (target.z >= 0.0 && ubuf.formation.y > .5) {
        float progress = ubuf.formation.y > 1.5 && ubuf.formation.y < 2.5 ? 1.0
            : smoothstep(target.z, target.w, ubuf.formation.y > 2.5 ? ubuf.formation.w : ubuf.formation.x);
        float solid = ubuf.solidFill.z < .5 ? 0.0
            : (ubuf.solidFill.x == ubuf.solidFill.y ? step(ubuf.solidFill.y, progress)
               : smoothstep(ubuf.solidFill.x, ubuf.solidFill.y, progress));
        if (ubuf.formation.y > 2.5) {
            progress *= 1.0 - smoothstep(0.0, 1.0, ubuf.formation.z);
            solid *= 1.0 - smoothstep(0.0, .25, ubuf.formation.z);
        }
        // Individual particles settle throughout the letter's formation interval.
        // At 75% glyph completion roughly three quarters have reached their outline.
        float arrival = mix(.05, 1.0, clamp((seed.w - .35) / .65, 0.0, 1.0));
        float gathered = smoothstep(max(0.0, arrival - .20), arrival, progress);
        // Keep the native current moving underneath the gathering path. Its tangent
        // bends the approach and release; the envelope has zero slope at both ends.
        vec2 current = normalize(vec2(.8 * aspect, .5)
                       + .35 * vec2(cos(q.y + t), sin(q.x - t)));
        vec2 delta = target.xy - uv;
        float distance = length(delta * vec2(aspect, 1.0));
        vec2 tangent = current / vec2(aspect, 1.0) * min(distance * .6, .20);
        float arc = 16.0 * gathered * gathered * (1.0 - gathered) * (1.0 - gathered);
        uv = mix(uv, target.xy, gathered) + tangent * arc;
        perspective = mix(perspective, 1.0, gathered);
        haze *= 1.0 - gathered;
        float textAlpha = clamp(ubuf.textColor.a * mix(.65, 1.0, seed.w) * ubuf.appearance.x * ubuf.qt_Opacity, 0.0, 1.0);
        particleColor = mix(particleColor, vec4(ubuf.textColor.rgb * textAlpha, textAlpha), gathered) * (1.0 - solid);
    }
    sprite = corner;
    center = uv;
    float radius = ubuf.scene.w * mix(.75, 1.1, seed.w) * clamp(perspective, .45, 2.0);
    vec2 direction = normalize(vec2(.8 * aspect, .5) + .35 * vec2(cos(q.y + t), sin(q.x - t)));
    vec2 normal = vec2(-direction.y, direction.x);
    vec2 offset = direction * corner.x * 1.25 + normal * corner.y;
    gl_Position = ubuf.qt_Matrix * vec4(uv * ubuf.scene.xy + offset * radius, 0.0, 1.0);
}
