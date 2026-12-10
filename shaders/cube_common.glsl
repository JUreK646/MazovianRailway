#ifndef CUBE_COMMON_GLSL
#define CUBE_COMMON_GLSL
uniform int uFace;
vec3 cubeDir(int face, vec2 uv01) {
    vec2 uv = uv01 * 2.0 - 1.0;
    vec3 d;
    if (face == 0) d = vec3(1.0, -uv.y, -uv.x);
    else if (face == 1) d = vec3(-1.0, -uv.y, uv.x);
    else if (face == 2) d = vec3(uv.x, 1.0, uv.y);
    else if (face == 3) d = vec3(uv.x, -1.0, -uv.y);
    else if (face == 4) d = vec3(uv.x, -uv.y, 1.0);
    else d = vec3(-uv.x, -uv.y, -1.0);
    return normalize(d);
}
vec2 hammersley(uint i, uint n) {
    uint b = bitfieldReverse(i);
    return vec2(float(i) / float(n), float(b) * 2.3283064365386963e-10);
}
vec3 importanceSampleGGX(vec2 Xi, float a, vec3 N) {
    float phi = 2.0 * PI * Xi.x;
    float cosT = sqrt((1.0 - Xi.y) / (1.0 + (a * a - 1.0) * Xi.y));
    float sinT = sqrt(1.0 - cosT * cosT);
    vec3 H = vec3(sinT * cos(phi), sinT * sin(phi), cosT);
    vec3 up = abs(N.z) < 0.999 ? vec3(0, 0, 1) : vec3(1, 0, 0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    return normalize(T * H.x + B * H.y + N * H.z);
}
#endif
