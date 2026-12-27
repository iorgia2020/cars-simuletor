// Dents of the player's car. They are kept in the space of its model: fDents[2k] place and radius, fDents[2k + 1] push of the metal
#ifndef DAMAGE_HLSLI
#define DAMAGE_HLSLI

float3 dentPush(float3 p) {
    float3 sum = 0;
    uint count = uint(fDamage.x);
    [loop] for (uint k = 0; k < count; k++) {
        float3 d = p - fDents[k * 2].xyz, push = fDents[k * 2 + 1].xyz;
        float r = fDents[k * 2].w, t = saturate(1 - dot(d, d) / (r * r));
        float3 q = p * 8.5 + float(k) * 2.1;
        float wave = q.y + 0.55 * q.x - 0.35 * q.z + 0.8 * sin(q.z * 0.7 + q.x * 0.9), other = q.z * 0.9 - 0.6 * q.y + q.x * 0.8 + 0.7 * sin(q.y * 1.1);
        float folds = 0.75 - 1.5 * sqrt(sin(wave) * sin(wave) + 0.02) + 0.55 * (0.6 - sqrt(sin(other * 1.3) * sin(other * 1.3) + 0.015)); // sharp ridges of crumpled sheet metal with flat pieces between them
        sum += push * (t * t * (1 + 0.24 * folds * (0.25 + 0.75 * t)));
    }
    float l = length(sum);
    return l > 0.45 ? sum * (0.45 / l) : sum;
}
float3 dentNormal(float3 p, float3 n) {
    static const float e = 0.008;
    float3 o = dentPush(p);
    float3 a = float3(1, 0, 0) + (dentPush(p + float3(e, 0, 0)) - o) / e, b = float3(0, 1, 0) + (dentPush(p + float3(0, e, 0)) - o) / e, c = float3(0, 0, 1) + (dentPush(p + float3(0, 0, e)) - o) / e;
    float3 m = n.x * cross(b, c) + n.y * cross(c, a) + n.z * cross(a, b);
    return dot(m, n) > 0.05 ? normalize(m) : normalize(m + n * 0.5);
}
float dentWear(float3 p) { // how much the paint has suffered, 0..1
    float most = 0;
    uint count = uint(fDamage.x);
    [loop] for (uint k = 0; k < count; k++) {
        float3 d = p - fDents[k * 2].xyz;
        float r = fDents[k * 2].w * 0.85, t = saturate(1 - dot(d, d) / (r * r));
        most = max(most, t * saturate(length(fDents[k * 2 + 1].xyz) * 7));
    }
    return most;
}
// Scratches down to the primer and the bare metal. Returns how much of the paint is gone
float scratched(float3 p) {
    float wear = dentWear(p);
    if (wear < 0.05) return 0;
    // Long scratches in the direction in which things slid along, and spots where the paint has flaked off at the folds
    float3 q = p * 7;
    float2 at = float2(p.y + 0.55 * p.x, p.z + 0.4 * p.x); // across and along the scratches
    float run = 0.5 + 0.5 * sin(at.x * 310 + 5 * sin(at.y * 2.3) + 2 * sin(at.x * 37)), gate = 0.5 + 0.5 * sin(at.x * 61 + 1.7 * sin(at.y * 3.1));
    float spots = 0.5 + 0.25 * (sin(q.x * 3.1 + 2 * sin(q.y * 1.3)) + sin(q.z * 3.7 + 2 * sin(q.y * 1.9 + q.x)));
    float lines = smoothstep(0.80, 0.97, run) * smoothstep(0.45, 0.8, gate) * smoothstep(0.25, 0.6, wear);
    float ragged = sin(p.y * 97 + 3 * sin(p.z * 71)) * sin(p.z * 83 + 2.5 * sin(p.x * 77 + p.y * 59));
    return max(lines * 0.8, smoothstep(0.93, 0.985, wear * 0.72 + spots * 0.33 + ragged * 0.05));
}
// Cracks in a pane that lies about across "side": 0 clear .. 1 white line. c: where it was hit
float cracks(float2 p, float2 c) {
    float2 d = p - c;
    float r = length(d) + 1e-4, a = atan2(d.y, d.x) / (2 * PI) + 0.5, best = 0;
    [loop] for (uint k = 0; k < 2; k++) {
        float n = k ? 23 : 13, turn = a * n + 0.45 * sin(r * (9 + 5 * float(k)) + floor(a * n) * 2.4);
        float away = abs(frac(turn) - 0.5) * r * 2 * PI / n; // metres to the middle of the line
        best = max(best, (1 - smoothstep(0.0006, 0.0022, away)) * smoothstep(1.3 + 0.4 * float(k), 0.3, r));
    }
    float cell = floor(a * 13), ring = r * (1 + 0.12 * abs(frac(a * 13) - 0.5));
    float w = 0.055 + 0.06 * r, near = abs(frac(ring / w + frac(sin(cell * 12.9898) * 43758.5) * 0.5) - 0.5) * w;
    best = max(best, (1 - smoothstep(0.0006, 0.0020, near)) * smoothstep(0.55, 0.15, r));
    return max(best, smoothstep(0.05, 0.015, r) * 0.8);
}
uint glassState(uint pane) { return (uint(fDamage.y) >> (pane * 2)) & 3; } // 0 windscreen, 1 rear window, 2 left, 3 right: 0 whole, 1 cracked, 2 gone
bool lampBroken(uint lamp) { return (uint(fDamage.z) >> lamp) & 1; }      // 0 front left, 1 front right, 2 rear left, 3 rear right
float2 paneHit(uint pane, float3 p, uint car) { // the dent that broke it, in the plane of the pane; car: 2 Skyline, 3 Smart, whose rear window stands upright
    float3 c = fDents[0].xyz;
    float least = 1e9;
    uint count = uint(fDamage.x);
    [loop] for (uint k = 0; k < count; k++) {
        float l = length(fDents[k * 2].xyz - (pane == 0 ? float3(0, 1.1, -0.5) : (pane == 1 ? float3(0, 1.2, 1.6) : float3(pane == 2 ? -0.7 : 0.7, 1.1, 0.1)))) - length(fDents[k * 2 + 1].xyz) * 2;
        if (l < least) least = l, c = fDents[k * 2].xyz;
    }
    if (pane == 0) return float2(clamp(c.x, -0.5, 0.5), -0.62);
    if (pane == 1) return float2(clamp(c.x, -0.4, 0.4), car == 3 ? 1.20 : (car == 2 ? 1.30 : 1.75));
    return float2(1.02, clamp(c.z, -0.2, 1.1));
}
float paneCracks(uint pane, float3 p, uint car) { return cracks(pane == 1 && car == 3 ? p.xy : (pane < 2 ? p.xz : p.yz), paneHit(pane, p, car)); }
#endif
