#include "road.hlsli"

GBuffer psRoad(WorldVertex i) { return pack(roadSurface(i), i.now, i.before); }

GBuffer psMark(WorldVertex i) { // white and yellow lines, worn by tyres; the stones of the asphalt show through
    Place p = placeOn(i.world.xz);
    float distance = length(i.world - fCamera), near = 1 - smoothstep(30, 90, distance);
    float4 fine = pattern(p, 1171), tiny = pattern(p, 5851);
    float stones = lum(look(T_OLD_ASPHALT, p, 3413).rgb) / lum(mean_asphalt_old_a);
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
