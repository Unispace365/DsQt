#version 440
layout(location=0) in vec2 uv;
layout(location=1) in vec2 corner;
layout(location=2) in vec2 seed;
layout(location=0) out vec2 sprite;
layout(location=1) out vec4 color;
layout(location=2) out vec2 center;
layout(std140,binding=0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 scene;
    vec4 effect; // flock strength, formation, video, solid opacity
} ubuf;
layout(binding=1) uniform sampler2D sourceMedia;
void main() {
    vec4 sampled=texture(sourceMedia,uv);
    float alpha=sampled.a;
    vec3 rgb=sampled.rgb/max(alpha,.00001);
    float luma=dot(rgb,vec3(.2126,.7152,.0722));
    vec2 p=uv-.5;
    float t=ubuf.scene.z*.32;
    vec2 flow=vec2(sin(p.x*8.+sin(p.y*5.-t)*1.8+t)+.4*sin(p.y*17.+t),
                   cos(p.y*9.+sin(p.x*4.+t*.7)*1.9-t*.8)+.4*cos(p.x*16.-t));
    float strength=ubuf.effect.x*(ubuf.effect.z>.5 ? 1. : 1.-ubuf.effect.y);
    p+=flow*vec2(ubuf.scene.y/max(ubuf.scene.x,1.),1.)*.065*strength;
    float depth=sin(p.x*5.+p.y*6.+t*.7);
    p*=(1.-.065*strength)/(1.+depth*.09*strength);
    vec2 freePosition=vec2(fract(uv.x+.12*sin(t+seed.x*6.28)),fract(uv.y+.14*cos(t*.8+seed.y*6.28)))-.5;
    p=mix(freePosition,p,smoothstep(0.,1.,ubuf.effect.y));
    center=p+.5;
    float radius=ubuf.scene.w*(.75+.4*luma)*(1.+depth*.1*strength);
    sprite=corner;
    color=vec4(min(rgb*1.15,vec3(1.))*alpha,alpha)*ubuf.qt_Opacity*(1.-ubuf.effect.w);
    gl_Position=ubuf.qt_Matrix*vec4(center*ubuf.scene.xy+corner*radius*.5,0.,1.);
}
