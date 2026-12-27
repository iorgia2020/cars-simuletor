#include "road.hlsli"

GBuffer psRoad(WorldVertex i) { return pack(roadSurface(i), i.now, i.before); }

GBuffer psMark(WorldVertex i) { // white and yellow lines, worn by tyres; the stones of the asphalt show through
    Place p = placeOn(i.world.xz);
    float distance = length(i.world - fCamera), near = 1 - smoothstep(30, 90, distance);
    float4 fine = pattern(p, 1171), tiny = pattern(p, 5851);
    float stones = lum(look(T_OLD_ASPHALT, p, 3413).rgb) / lum(mean_asphalt_old_a);
    if (i.uv.z > 1.5) { // a ditch of concrete below a slope: 0 at the road, 1 at the slope; earth and leaves lie in it
        float3 concrete = look(T_CONCRETE, p, 2731).rgb / mean_concrete_a;
        float pixel = max(fwidth(i.uv.y), 1e-4), joint = saturate((0.008 + pixel * 0.5 - abs(frac(i.uv.y / 4) - 0.5) * 4) / pixel) * saturate(0.016 / pixel);
        float ragged = (fine.r - 0.5) * 0.10 + (tiny.g - 0.5) * 0.05;
        clip(min(i.uv.x - 0.02, 0.97 - i.uv.x) + ragged);
        float low = 1 - smoothstep(0.05, 0.42, abs(i.uv.x - 0.55)), dirt = saturate(low * smoothstep(0.30, 0.70, pattern(p, 163).r * 0.6 + fine.g * 0.5) * 1.3);
        Surface g = defaultSurface();
        g.albedo = float3(0.30, 0.29, 0.265) * concrete * (0.80 + 0.35 * fine.a) * (0.72 + 0.28 * smoothstep(0, 0.6, abs(i.uv.x - 0.55) * 2)) * (1 - 0.5 * joint);
        g.albedo = lerp(g.albedo, look(T_SOIL, p, 1638).rgb * 0.9, dirt * near);
        g.roughness = 0.9;
        float lean = (i.uv.x < 0.55 ? 1 : -1) * 0.28; // both sides lean to the middle
        float2 across = float2(ddx(i.uv.x), ddy(i.uv.x)), wx = float2(ddx(i.world.x), ddy(i.world.x)), wz = float2(ddx(i.world.z), ddy(i.world.z));
        float det = wx.x * wz.y - wx.y * wz.x;
        float2 way = abs(det) > 1e-12 ? float2(across.x * wz.y - across.y * wz.x, across.y * wx.x - across.x * wx.y) / det : 0;
        float l_ = length(way);
        g.normal = normalize(i.normal + (l_ > 1e-4 ? float3(way.x, 0, way.y) / l_ * lean : 0));
        g.occlusion = 0.75 + 0.25 * abs(i.uv.x - 0.55) * 2;
        float w = fWeather.x;
        g.albedo *= lerp(1, 0.55, w), g.roughness = lerp(lerp(g.roughness, 0.3, w), 0.05, w * low * fWeather.z);
        return pack(g, i.now, i.before);
    }
    if (i.uv.z > 0.5) { // the gutter: concrete, a joint every three metres, drains. uv: 0 at the kerb, metres along it
        float3 concrete = look(T_CONCRETE, p, 2731).rgb / mean_concrete_a;
        float pixel = max(fwidth(i.uv.y), 1e-4), joint = saturate((0.006 + pixel * 0.5 - abs(frac(i.uv.y / 3) - 0.5) * 3) / pixel) * saturate(0.012 / pixel);
        float low = smoothstep(0.75, 0.05, i.uv.x), dirt = saturate(low * 0.45 + 0.45 * smoothstep(0.35, 0.75, pattern(p, 163).g * 0.6 + fine.r * 0.4));
        Surface g = defaultSurface();
        g.albedo = float3(0.285, 0.275, 0.255) * concrete * (0.82 + 0.3 * tiny.r) * (1 - 0.45 * dirt) * (1 - 0.5 * joint);
        g.albedo *= 1 - 0.45 * smoothstep(0.93, 1.0, i.uv.x) * near; // the seam to the asphalt
        g.roughness = 0.85;
        g.normal = normalize(i.normal);
        float drain = fmod(i.uv.y, 26) - 13;
        if (abs(drain) < 0.27 && i.uv.x > 0.06 && i.uv.x < 0.94) { // a grille of iron
            float bar = abs(frac(drain * 18) - 0.5), rim = step(0.245, abs(drain)) + step(i.uv.x, 0.12) + step(0.88, i.uv.x);
            g.albedo = lerp(0.008, float3(0.085, 0.078, 0.070), saturate(smoothstep(0.20, 0.26, bar) + rim) * lerp(0.6, 1, near)) * (0.8 + 0.4 * fine.g);
            g.roughness = 0.5;
        }
        float w = fWeather.x, pool = w > 0.001 ? max(puddleAt(p), low * fWeather.z * 0.8) : 0;
        g.albedo *= lerp(1, 0.55, w);
        g.roughness = lerp(lerp(g.roughness, 0.25, w), 0.04, pool);
        return pack(g, i.now, i.before);
    }
    float worn = lerp(0.03, 0.26, smoothstep(0.48, 0.78, pattern(p, 163).b * 0.6 + pattern(p, 27).r * 0.4)); // how much of the paint has gone here
    worn += 0.14 * smoothstep(0.45, 0.50, abs(i.uv.x - 0.5) + 0.06 * (fine.a - 0.5)); // the edges go first
    float grain = saturate(tiny.a * 0.45 + fine.a * 0.25 + (1.35 - stones) * 0.45); // high stones lose their paint first
    float paint = lerp(1 - worn * 0.65, 1 - smoothstep(grain - 0.10, grain + 0.10, worn), near);
    clip(paint - 0.04 - 0.92 * ditherNoise(i.position.xy));
    Surface s = defaultSurface();
    float wet = fWeather.x, puddle = wet > 0.001 ? puddleAt(p) : 0;
    s.albedo = i.colour.rgb * i.colour.rgb * lerp(0.50, 0.68, fine.g) * lerp(1, 0.75, wet) * (0.84 + 0.16 * min(stones, 1.5));
    s.normal = normalize(i.normal);
    s.roughness = lerp(lerp(0.62, 0.2, wet), 0.04, puddle);
    return pack(s, i.now, i.before);
}
