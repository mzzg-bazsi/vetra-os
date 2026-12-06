#version 440
// Slowly drifting colour light behind the glass panels. Three soft gaussian blobs over a
// graphite base, a vignette, and 1-LSB noise against banding. Cheap enough for 60 fps on a Pi 4.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float aspect;
    vec4 colorA;
    vec4 colorB;
    vec4 colorC;
};

float blob(vec2 p, vec2 c, float spread) {
    vec2 d = p - c;
    return exp(-dot(d, d) * spread);
}

void main() {
    vec2 uv = qt_TexCoord0;
    vec2 p = vec2(uv.x * aspect, uv.y);
    float t = time;
    vec2 c1 = vec2(aspect * (0.22 + 0.10 * sin(t * 0.21)), 0.28 + 0.10 * cos(t * 0.17));
    vec2 c2 = vec2(aspect * (0.80 + 0.08 * cos(t * 0.13)), 0.76 + 0.12 * sin(t * 0.19));
    vec2 c3 = vec2(aspect * (0.56 + 0.16 * sin(t * 0.11 + 1.7)), 0.10 + 0.08 * sin(t * 0.23));

    vec3 col = vec3(0.027, 0.031, 0.043);
    col += colorA.rgb * blob(p, c1, 3.2) * 0.42;
    col += colorB.rgb * blob(p, c2, 2.6) * 0.36;
    col += colorC.rgb * blob(p, c3, 4.0) * 0.30;

    float vignette = smoothstep(1.05, 0.25, length(uv - 0.5) * 1.35);
    col *= mix(0.62, 1.0, vignette);

    float n = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    col += (n - 0.5) / 255.0;
    fragColor = vec4(col, 1.0) * qt_Opacity;
}
