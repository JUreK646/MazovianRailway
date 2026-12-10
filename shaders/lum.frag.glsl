// Logarytm luminancji (do sredniej przez mipmapy), centrum ekranu wazone mocniej.
layout(binding = 0) uniform sampler2D tSrc;
in vec2 vUV;
out float oLum;
void main() {
    vec3 c = textureLod(tSrc, vUV, 0.0).rgb;
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    oLum = log2(clamp(l, 1e-4, 1e4));
}
