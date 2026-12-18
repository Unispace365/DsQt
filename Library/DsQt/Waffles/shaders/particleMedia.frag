#version 440
layout(location=0) in vec2 sprite;
layout(location=1) in vec4 color;
layout(location=2) in vec2 center;
layout(location=0) out vec4 fragColor;
void main() {
    if(any(lessThan(center,vec2(0.))) || any(greaterThan(center,vec2(1.)))) discard;
    float radius=length(sprite);
    if(radius>1.) discard;
    fragColor=color*(1.-smoothstep(.48,1.,radius));
}
