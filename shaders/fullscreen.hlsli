#ifndef FULLSCREEN_HLSLI
#define FULLSCREEN_HLSLI
struct Screen {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
Screen fullscreen(uint i) {
    Screen s;
    s.uv = float2(i & 2, (i << 1) & 2); // counter-clockwise
    s.position = float4(s.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return s;
}
#endif
