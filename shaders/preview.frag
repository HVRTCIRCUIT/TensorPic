#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform Preview {
    mat4 qt_Matrix;
    float qt_Opacity;
    float effect;
    float split;
    float compare;
    float hasResult;
};
layout(binding = 1) uniform sampler2D originalTexture;
layout(binding = 2) uniform sampler2D resultTexture;

vec3 decode(vec3 s) {
    return mix(s / 12.92, pow((max(s, vec3(0.0)) + 0.055) / 1.055, vec3(2.4)),
               greaterThan(s, vec3(0.04045)));
}
vec3 encode(vec3 l) {
    return mix(l * 12.92, 1.055 * pow(max(l, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055,
               greaterThan(l, vec3(0.0031308)));
}
void main() {
    vec4 a = texture(originalTexture, qt_TexCoord0);
    if (hasResult < 0.5 || (compare > 0.5 && qt_TexCoord0.x < split) || effect <= 0.0) {
        fragColor = a * qt_Opacity;
        return;
    }
    vec4 b = texture(resultTexture, qt_TexCoord0);
    vec3 beforeColor = decode(a.rgb / max(a.a, 0.000001));
    vec3 afterColor = decode(b.rgb / max(b.a, 0.000001));
    fragColor = vec4(encode(mix(beforeColor, afterColor, effect)) * a.a, a.a) * qt_Opacity;
}
