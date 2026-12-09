#include "MatterScene.h"
#include <cmath>

namespace md::ui::matter
{

//==============================================================================
// GPU version
//==============================================================================
const char* vertexShader()
{
    return R"(
attribute vec2 position;
void main()
{
    gl_Position = vec4 (position, 0.0, 1.0);
}
)";
}

const char* fragmentShader()
{
    return R"(
#ifdef GL_ES
precision highp float;
#endif
uniform vec2 uRes;
uniform float uTime;
uniform vec3 uAccent;
uniform vec4 uBands;    // low, mid, high, level
uniform vec4 uSurf;     // bubbles, spikes, facets, pores
uniform vec4 uSurf2;    // crystal, frost, tension, wow
uniform vec4 uAir;      // fog, iridescence, squash, sway
uniform vec4 uFlow;     // freeze, laminar, reverse, mistFrozen
uniform vec4 uGrav;     // heavy, light, bridge, ghostGlow
uniform float uHeat;
uniform float uK;
uniform float uQuality;  // 1 = full; lower on a slow GPU: fewer, longer steps
uniform vec4 uCounts;   // live balls, shards, ghosts, sparks (packed at the start of their arrays)
uniform vec4 uPoles[2]; // wider: the left and right bodies (x, y, z, radius)
uniform vec4 uBalls[16];
uniform vec4 uBallShape[16];
uniform vec4 uBallCol[16];
uniform vec4 uShards[8];
uniform vec4 uShardRot[8];
uniform vec4 uGhosts[4];
uniform vec4 uSparks[24];
uniform vec4 uSparkCol[24];
uniform vec4 uFx[10];
uniform float uFxLayer[10];
uniform vec4 uFxMix;    // average colour of the running effects, presence
uniform vec4 uMatter;   // spectral brightness (0 sub / obsidian ... 1 bright / ghost white), curl warp, -, -
uniform vec3 uGhostCol;
uniform vec3 uMistCol;
uniform vec3 uShardCol;

float gMat;

float hash12 (vec2 p)
{
    vec3 p3 = fract (vec3 (p.xyx) * 0.1031);
    p3 += dot (p3, p3.yzx + 33.33);
    return fract ((p3.x + p3.y) * p3.z);
}

float hash13 (vec3 p3)
{
    p3 = fract (p3 * 0.1031);
    p3 += dot (p3, p3.zyx + 31.32);
    return fract ((p3.x + p3.y) * p3.z);
}

vec3 hash33 (vec3 p)
{
    p = fract (p * vec3 (0.1031, 0.1030, 0.0973));
    p += dot (p, p.yxz + 33.33);
    return fract ((p.xxy + p.yxx) * p.zyx);
}

float vnoise (vec3 p)
{
    vec3 i = floor (p);
    vec3 f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    float a = mix (hash13 (i), hash13 (i + vec3 (1.0, 0.0, 0.0)), f.x);
    float b = mix (hash13 (i + vec3 (0.0, 1.0, 0.0)), hash13 (i + vec3 (1.0, 1.0, 0.0)), f.x);
    float c = mix (hash13 (i + vec3 (0.0, 0.0, 1.0)), hash13 (i + vec3 (1.0, 0.0, 1.0)), f.x);
    float d = mix (hash13 (i + vec3 (0.0, 1.0, 1.0)), hash13 (i + vec3 (1.0, 1.0, 1.0)), f.x);
    return mix (mix (a, b, f.y), mix (c, d, f.y), f.z);
}

// Cellular noise (nearest of 8 jittered points): distance to the nearest point and its id.
vec2 cells (vec3 p)
{
    vec3 i = floor (p);
    vec3 f = fract (p);
    vec3 base = step (vec3 (0.5), f) - 1.0;
    float best = 8.0;
    float id = 0.0;
    for (int k = 0; k < 8; k++)
    {
        float fk = float (k);
        vec3 g = base + vec3 (mod (fk, 2.0), mod (floor (fk * 0.5), 2.0), floor (fk * 0.25));
        vec3 h = hash33 (i + g);
        vec3 r = g + 0.25 + 0.5 * h - f;
        float d = dot (r, r);
        if (d < best) { best = d; id = h.z; }
    }
    return vec2 (sqrt (best), id);
}

float smin (float a, float b, float k)
{
    float h = clamp (0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix (b, a, h) - k * h * (1.0 - h);
}

vec2 rot (vec2 v, float a)
{
    return vec2 (cos (a) * v.x - sin (a) * v.y, sin (a) * v.x + cos (a) * v.y);
}

// One metaball: sphere, cube (freeze) or cut gem (bit), squashed / stretched by its shape.
float ballDist (vec4 b, vec4 s, vec3 p)
{
    vec3 v = (p - b.xyz) / s.xyz;
    float len = length (v);
    if (uSurf2.x + uSurf.z > 0.001)
    {
        vec3 a = abs (v);
        float cube = max (a.x, max (a.y, a.z)) * 1.08;
        float gem = max (cube * 0.93, (a.x + a.y + a.z) * 0.64);
        len = mix (len, cube, uSurf2.x);
        len = mix (len, gem, uSurf.z);
    }
    return (len - b.w) * min (s.x, min (s.y, s.z));
}

// The laws that bend the whole chamber's space.
vec3 warp (vec3 p)
{
    float t = uTime;
    p.y = -1.0 + (p.y + 1.0) * (1.0 + 0.9 * uGrav.x);        // pitch down: sags onto the floor...
    p.xz /= 1.0 + 0.35 * uGrav.x;                               // ...and spreads
    p.y *= 1.0 + 0.45 * uAir.z;                                 // breaker volume: pressed down
    p.x /= 1.0 + 0.75 * uFlow.y;                                // half-time: drawn out...
    p.x += uFlow.y * 0.07 * sin (p.y * 16.0 + t * 1.5);         // ...into sliding laminar sheets
    p.xz = rot (p.xz, uFlow.z * 1.8 * p.y);                     // reverse: the flow twists back
    // Constant flow of the substance: a cheap curl-like field of nested sines bends space, so the cluster
    // never settles into a round shape.
    float cw = uMatter.y;
    p += cw * 0.13 * vec3 (sin (p.y * 2.1 + t * 0.71 + sin (p.z * 1.3 + t * 0.43)),
                           sin (p.z * 1.9 - t * 0.63 + sin (p.x * 1.7 - t * 0.29)),
                           sin (p.x * 2.3 + t * 0.52 + sin (p.y * 1.1 - t * 0.37)));
    p.x += uSurf2.w * 0.14 * sin (p.y * 1.8 + t * 0.9);         // tape wow: slow jelly wobble
    p.y += uSurf2.w * 0.07 * sin (p.x * 1.4 - t * 0.7);
    return p;
}

float field (vec3 p)
{
    float d = 10.0;
    for (int i = 0; i < 16; i++)
    {
        if (float (i) >= uCounts.x) break;
        vec4 b = uBalls[i];
        if (b.w > 0.001) d = smin (d, ballDist (b, uBallShape[i], p), uK);
    }
    if (uGrav.z > 0.001)
    {
        // Wider + mono bass: a tense liquid bridge (thinnest in the middle) holds the two bodies.
        vec3 a = uPoles[0].xyz;
        vec3 ba = uPoles[1].xyz - a;
        vec3 pa = p - a;
        float h = clamp (dot (pa, ba) / max (dot (ba, ba), 0.0001), 0.0, 1.0);
        float r = uGrav.z * (0.45 + 2.2 * (h - 0.5) * (h - 0.5));
        d = smin (d, length (pa - ba * h) - r, 0.12);
    }
    return d;
}

float shardsDist (vec3 p, float d)   // d: the distance to beat (shards farther than that are skipped)
{
    for (int i = 0; i < 8; i++)
    {
        if (float (i) >= uCounts.y) break;
        vec4 s = uShards[i];
        if (s.w > 0.001 && length (p - s.xyz) - 1.7 * s.w < d)
        {
            vec4 cs = uShardRot[i];   // cos / sin of the two spin angles
            vec3 q = p - s.xyz;
            q.xz = vec2 (cs.x * q.x - cs.y * q.z, cs.y * q.x + cs.x * q.z);
            q.xy = vec2 (cs.z * q.x - cs.w * q.y, cs.w * q.x + cs.z * q.y);
            q.y *= 0.62;
            vec3 aq = abs (q);
            d = min (d, (aq.x + aq.y + aq.z - s.w) * 0.5);
        }
    }
    return d;
}

float map (vec3 p)
{
    vec3 w = warp (p);
    float d = field (w);
    float t = uTime;
    float calm = (1.0 - 0.65 * uSurf2.z) * (1.0 - uFlow.x);     // surface tension and ice quiet the waves
    if (d < 1.0)   // the waves are tiny: only worth computing near the matter
    {
        d += calm * uBands.y * 0.07 * sin (2.7 * w.x + t * 1.3) * sin (2.3 * w.y - t * 1.1) * sin (2.9 * w.z + t * 0.7);
        d += calm * (1.0 + 1.5 * uGrav.y) * uBands.z * 0.016 * sin (17.0 * w.x + t * 9.0) * sin (15.0 * w.y + t * 7.0) * sin (13.0 * w.z + t * 5.0);
        if (uGrav.y > 0.001) d += uGrav.y * 0.025 * sin (9.0 * w.x + t * 11.0) * sin (8.0 * w.y - t * 9.0) * sin (10.0 * w.z + t * 13.0);
        if (uHeat > 0.001) d += uHeat * 0.02 * sin (7.0 * w.x + t * 3.0) * sin (6.0 * w.y + t * 2.5) * sin (7.0 * w.z + t * 2.0);
    }

    if (d < 0.4 + 0.5 * uSurf.y)   // fine relief only near the surface (spikes reach further)
    {
        if (uSurf.x > 0.001)
        {
            // Tube / tape: blisters swell, rise and pop like a boil.
            vec2 c = cells (w * 4.2 + vec3 (0.0, -t * 0.7, 0.0));
            float ph = fract (c.y * 5.3 + t * (0.6 + 0.6 * uBands.w));
            float blister = smoothstep (0.12 + 0.3 * ph, 0.0, c.x);
            d -= uSurf.x * 0.12 * blister * blister * sin (3.14159 * ph);
        }
        if (uSurf.y > 0.001)
        {
            // Diode / fold: ferrofluid in a strong field, spikes along the radius of the nearest body.
            vec3 cen = uBalls[0].xyz;
            float best = uBalls[0].w > 0.001 ? length (w - cen) - uBalls[0].w : 99.0;
            for (int k = 0; k < 2; k++)
            {
                if (uPoles[k].w > 0.001)
                {
                    float dk = length (w - uPoles[k].xyz) - uPoles[k].w;
                    if (dk < best) { best = dk; cen = uPoles[k].xyz; }
                }
            }
            vec3 dir = normalize (w - cen + vec3 (0.0001));
            vec2 c = cells (dir * 4.6 + vec3 (0.0, 0.0, t * 0.03));
            float cone = max (1.0 - c.x * 2.4, 0.0);
            d -= uSurf.y * (0.12 + 0.3 * uBands.z + 0.12 * uBands.w) * cone * cone * cone;
            float ridge = 1.0 - abs (sin (3.1 * w.x + 2.3 * w.y + t * 0.6));
            d -= uSurf.y * 0.05 * ridge * ridge * ridge;
        }
        if (uSurf.z > 0.001)
        {
            // Bit: stepped terraces cut into the facets.
            d += uSurf.z * 0.045 * ((fract (w.y * 6.0 + 0.5) - 0.5) + 0.6 * (fract (w.x * 5.0 + 0.5) - 0.5));
        }
        if (uSurf.w > 0.001)
        {
            // Tape: eroded, porous, granular.
            vec2 c = cells (w * 8.5);
            d += uSurf.w * 0.045 * smoothstep (0.3, 0.0, c.x);
            d += uSurf.w * 0.012 * (vnoise (w * 38.0) - 0.5);
        }
    }

    gMat = 0.0;
    float sh = shardsDist (p, d);
    if (sh < d) { d = sh; gMat = 1.0; }
    return d;
}

float mist (vec3 p)
{
    // Reverb: a dense, slow cloud; frozen, it crystallises into hard-edged flakes hanging in the air.
    float t = uTime * (1.0 - uFlow.w);
    float n = vnoise (p * 2.3 + vec3 (0.0, t * 0.25, t * 0.15)) * 0.65 + vnoise (p * 5.1 - vec3 (t * 0.2, 0.0, 0.0)) * 0.35;
    return mix (n, smoothstep (0.52, 0.56, n) * 1.4, uFlow.w);
}

void main()
{
    vec2 frag = gl_FragCoord.xy;
    vec2 uv = (frag - 0.5 * uRes) / uRes.y;
    uv = rot (uv, uAir.w * 0.12);

    vec3 ro = vec3 (0.0, 0.0, -4.2);
    vec3 rd = normalize (vec3 (uv * 0.62, 1.0));
    float br = uMatter.x;
    vec3 ghostWhite = vec3 (0.90, 0.93, 1.0);
    vec3 glowCol = mix (mix (uAccent * 0.5, ghostWhite, br), uFxMix.rgb, uFxMix.w * 0.7);

    vec3 col = vec3 (0.0015, 0.0015, 0.0024);
    col += glowCol * 0.02 * exp (-3.0 * dot (uv, uv));

    float t = 0.0;
    float minD = 100.0;
    float mistAcc = 0.0;
    float ghostAcc = 0.0;
    float mat = 0.0;
    bool hit = false;
    bool volume = uAir.x > 0.001 || uGrav.w > 0.001;
    float soft = 1.0 + 3.0 * uAir.x;
    float stepFactor = 0.75 - 0.3 * max (uSurf.y, uSurf.z) - 0.12 * max (uSurf.x, uSurf.w) - 0.1 * uFlow.y;
    float bb = dot (ro, rd);
    float disc = bb * bb - (dot (ro, ro) - 3.4 * 3.4);
    if (disc > 0.0)
    {
        t = max (0.0, -bb - sqrt (disc));
        float tMax = -bb + sqrt (disc);
        float maxSteps = 56.0 + 64.0 * uQuality;
        float volumeStep = 0.2 + 0.2 * (1.0 - uQuality);
        for (int i = 0; i < 120; i++)
        {
            if (float (i) >= maxSteps) break;
            vec3 p = ro + rd * t;
            float d = map (p);
            minD = min (minD, d);
            if (d < 0.0015 * t * soft) { hit = true; mat = gMat; break; }
            float stepLen = d * stepFactor;
            if (volume && d < 0.9)
            {
                stepLen = min (stepLen, volumeStep);
                if (uAir.x > 0.001) mistAcc += uAir.x * mist (p) * exp (-max (d, 0.0) * 3.0) * stepLen;
                if (uGrav.w > 0.001)
                {
                    for (int g = 0; g < 4; g++)
                    {
                        if (float (g) >= uCounts.z) break;
                        vec4 gh = uGhosts[g];
                        if (gh.w > 0.001)
                            ghostAcc += (1.0 - 0.22 * float (g)) * exp (-abs (length (p - gh.xyz) - gh.w) * 16.0) * stepLen;
                    }
                }
            }
            t += stepLen;
            if (t > tMax) break;
        }
    }

    if (hit)
    {
        vec3 p = ro + rd * t;
        float eps = 0.0018 * (1.0 + 4.0 * uAir.x);
        vec2 e = vec2 (eps, -eps);
        vec3 n = normalize (e.xyy * map (p + e.xyy) + e.yyx * map (p + e.yyx) + e.yxy * map (p + e.yxy) + e.xxx * map (p + e.xxx));
        vec3 cell = floor (p * 140.0);
        if (uSurf2.y > 0.001)
        {
            vec3 g = vec3 (hash13 (cell), hash13 (cell + 17.0), hash13 (cell + 41.0)) - 0.5;
            n = normalize (n + g * uSurf2.y * 0.55);
        }
        vec3 v = -rd;
        float ndv = clamp (dot (n, v), 0.0, 1.0);
        float fres = 0.04 + 0.96 * pow (1.0 - ndv, 5.0);
        vec3 r = reflect (rd, n);

        // Colours of the running effects. They never average into mud: every point shows the DOMINANT
        // effect (a sharp softmax over the vein strengths), as liquid veins that flow with the mass, and the
        // rim shows the outer layers of the chain (dichroic Fresnel). The centre keeps the base material.
        vec3 veinCol = vec3 (1.0);
        vec3 rimCol = vec3 (1.0);
        float veinAmt = 0.0;
        float pres = 0.0;
        if (uFxMix.w > 0.001)
        {
            vec3 acc = vec3 (0.0);
            vec3 accRim = vec3 (0.0);
            float wsum = 0.0;
            float wRim = 0.0;
            vec3 q = p - uBalls[0].xyz;
            for (int i = 0; i < 10; i++)
            {
                vec4 f = uFx[i];
                if (f.w > 0.001)
                {
                    float fi = float (i);
                    vec3 dir = normalize (vec3 (sin (fi * 2.4 + 1.0), cos (fi * 1.7 + 0.3), sin (fi * 3.1 + 2.0)));
                    float sv = sin (dot (q, dir) * 3.4 + 1.6 * sin (dot (q.yzx, dir.zxy) * 2.3 + uTime * 0.5 + fi) + uTime * (0.35 + 0.05 * fi) + fi * 1.9);
                    float vein = smoothstep (0.35, 0.95, sv) * f.w;
                    float w = exp (12.0 * vein);
                    acc += f.rgb * w;
                    wsum += w;
                    veinAmt = max (veinAmt, vein);
                    float layer = uFxLayer[i];
                    float wr = exp (8.0 * f.w * (0.2 + layer * layer));
                    accRim += f.rgb * wr;
                    wRim += wr;
                }
            }
            veinCol = acc / max (wsum, 0.0001);
            rimCol = accRim / max (wRim, 0.0001);
            pres = uFxMix.w;
        }
        {
            // Bodies with a colour of their own (bounces droplets, the wider bodies).
            vec3 wp = warp (p);
            vec3 bc = vec3 (0.0);
            float bs = 0.0;
            float bw = 0.0;
            for (int i = 0; i < 16; i++)
            {
                if (float (i) >= uCounts.x) break;
                vec4 b = uBalls[i];
                if (b.w > 0.001)
                {
                    float k = exp (-max (ballDist (b, uBallShape[i], wp), 0.0) * 12.0);
                    bc += uBallCol[i].rgb * uBallCol[i].w * k;
                    bs += uBallCol[i].w * k;
                    bw += k;
                }
            }
            if (bs > 0.001)
            {
                float m = clamp (bs / max (bw, 0.0001), 0.0, 1.0);
                veinCol = mix (veinCol, bc / bs, m);
                veinAmt = max (veinAmt, m * 0.85);
                pres = max (pres, m);
            }
        }
        if (mat > 0.5) { veinCol = uShardCol; rimCol = uShardCol; veinAmt = 0.9; pres = 1.0; }

        // Base material from the spectrum: obsidian / graphite for sub-heavy sound, ghost white for bright sound.
        float film = ndv * 1.7 + 0.3 * sin (dot (p, vec3 (2.1, 1.7, 1.3)) + uTime * 0.35) + uBands.w * 0.6 + uHeat * 0.4;
        vec3 irid = 0.5 + 0.5 * cos (6.28318 * (film + vec3 (0.0, 0.33, 0.67)));
        vec3 obsidian = vec3 (0.010, 0.010, 0.013) + uAccent * 0.012;
        vec3 body = mix (obsidian, ghostWhite, br);
        vec3 refl = mix (vec3 (0.62, 0.64, 0.7), vec3 (1.0), br);
        refl = mix (refl, irid, uAir.y * 0.6);

        vec3 L1 = normalize (vec3 (-0.55, 0.75, -0.45));
        vec3 L2 = normalize (vec3 (0.85, 0.15, -0.35));
        float r1 = dot (r, L1);
        float r2 = dot (r, L2);
        float env = 0.01 + 0.05 * max (r.y, 0.0) + 0.6 * pow (max (r1, 0.0), 8.0) + 2.5 * smoothstep (0.93, 0.97, r1)
                  + 0.25 * pow (max (r2, 0.0), 12.0) + 0.8 * smoothstep (0.95, 0.985, r2);

        vec3 c = vec3 (0.002, 0.002, 0.004);
        c += body * (0.03 + 0.2 * uBands.w) * pow (ndv, 3.0);
        c += refl * env * fres * mix (2.0, 3.4, br);
        c += refl * pow (1.0 - ndv, 3.0) * mix (0.12, 0.7, br);
        c += ghostWhite * br * (0.05 + 0.45 * uBands.w + 0.25 * uSurf2.z) * pow (ndv, 1.4);      // translucent, luminous body
        float sp = smoothstep (0.985 + 0.008 * uSurf2.z, 0.995, r1) * 4.0 + smoothstep (0.99, 0.997, r2) * 2.0;
        c += vec3 (1.0) * sp * (1.0 - 0.6 * uSurf2.y) * (1.0 + uSurf2.z) * mix (0.7, 1.6, br);
        vec3 cBase = c;                                                                                    // the material alone
        if (pres > 0.001)
        {
            c += veinCol * veinAmt * (0.16 + 0.6 * uBands.w + 0.2 * uSurf2.z) * mix (1.0, 0.55, br);     // glowing veins
            c = mix (c, c * (0.3 + veinCol * 1.2), veinAmt * 0.5 * br);                                  // on ghost white: a stain
            c += rimCol * pres * pow (1.0 - ndv, 2.2) * 0.85;                                             // dichroic rim
        }
        c += vec3 (1.0, 0.42, 0.12) * uHeat * (0.02 + 0.7 * pow (1.0 - ndv, 3.0)) * (0.5 + uBands.w);
        c += mix (body, vec3 (0.5), 0.5) * uSurf2.y * 0.05 * (0.3 + 0.7 * max (dot (n, L1), 0.0));
        if (hash13 (cell + 7.0) > 0.994) c += vec3 (0.5) * uSurf2.y * max (dot (n, L1), 0.0);
        c = mix (c, c * vec3 (0.8, 0.95, 1.15) + vec3 (0.03, 0.05, 0.08) * (0.3 + fres), uFlow.x * 0.7);   // frozen solid: ice
        if (mat > 0.5) c += uShardCol * (0.2 + 0.8 * fres);
        float dissolve = uAir.x * smoothstep (0.6, 0.0, ndv);                                   // reverb: edges melt into mist
        c = mix (c, uMistCol * 0.22 + c * 0.25, dissolve * 0.85);
        // Tint, then rescale to the base: effects keep their hue but cannot lift the body much above
        // the luminance of its material, so a sub stays dark under any number of effects.
        float yBase = dot (cBase, vec3 (0.2126, 0.7152, 0.0722)), yNow = dot (c, vec3 (0.2126, 0.7152, 0.0722));
        float yLimit = yBase * 1.15 + 0.002;
        if (yNow > yLimit) c *= yLimit / yNow;
        col = c;
    }

    float halo = exp (-max (minD, 0.0) * 5.0);
    float around = mix (0.35, 1.0, br);   // halo, mist and ghosts glow less around dark matter
    if (! hit) col += glowCol * halo * (0.035 + 0.22 * br + 0.4 * uAir.x) * around;
    col += uMistCol * mistAcc * (0.8 + 1.4 * uFlow.w) * around;
    if (uFlow.w > 0.001 && mistAcc > 0.02 && hash12 (floor (frag * 0.5)) > 0.985) col += vec3 (0.6) * uFlow.w * min (mistAcc * 4.0, 1.0) * around;
    col += uGhostCol * ghostAcc * uGrav.w * 1.6 * around;

    for (int i = 0; i < 24; i++)
    {
        if (float (i) >= uCounts.w) break;
        vec4 s = uSparks[i];
        if (s.w > 0.001)
        {
            vec3 w = s.xyz - ro;
            float tt = dot (w, rd);
            if (tt > 0.0 && (! hit || tt < t))
            {
                vec3 off = w - rd * tt;
                col += mix (uSparkCol[i].rgb, vec3 (1.0), 0.45) * s.w * 0.00035 / (dot (off, off) + 0.00006);
            }
        }
    }

    col = vec3 (1.0) - exp (-col * 1.15);
    col = pow (col, vec3 (1.0 / 2.2));

    vec2 q = frag / uRes;
    vec2 vq = (q - 0.5) * vec2 (1.0, uRes.y / uRes.x) * 1.9;
    col *= 1.0 - 0.55 * dot (vq, vq);

    if (! hit)
    {
        float arm = 0.016 * uRes.y;
        float th = max (0.6, uRes.y / 640.0);
        for (int k = 0; k < 3; k++)
        {
            vec2 dc = abs (frag - vec2 (uRes.x * (0.3 + 0.2 * float (k)), uRes.y * 0.16));
            float cross = max (step (dc.y, th) * step (dc.x, arm), step (dc.x, th) * step (dc.y, arm));
            col = mix (col, vec3 (0.62, 0.64, 0.72), 0.11 * cross);
        }
    }

    col += (hash12 (frag + fract (uTime * 7.0) * 193.0) - 0.5) * 0.02;
    gl_FragColor = vec4 (col, 1.0);
}
)";
}

//==============================================================================
// CPU version: the same maths, line by line.
//==============================================================================
namespace
{
    struct V3
    {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        V3() = default;
        V3 (float a, float b, float c) : x (a), y (b), z (c) {}
        explicit V3 (float a) : x (a), y (a), z (a) {}
        explicit V3 (const Vec4& v) : x (v[0]), y (v[1]), z (v[2]) {}
        V3 operator+ (V3 o) const { return { x + o.x, y + o.y, z + o.z }; }
        V3 operator- (V3 o) const { return { x - o.x, y - o.y, z - o.z }; }
        V3 operator* (V3 o) const { return { x * o.x, y * o.y, z * o.z }; }
        V3 operator/ (V3 o) const { return { x / o.x, y / o.y, z / o.z }; }
        V3 operator* (float s) const { return { x * s, y * s, z * s }; }
        V3 operator- () const { return { -x, -y, -z }; }
        V3& operator+= (V3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    };
    inline float dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline float length (V3 a) { return std::sqrt (dot (a, a)); }
    inline V3 normalize (V3 a) { const float l = length (a); return l > 1.0e-9f ? a * (1.0f / l) : a; }
    inline float fract (float x) { return x - std::floor (x); }
    inline V3 fract3 (V3 a) { return { fract (a.x), fract (a.y), fract (a.z) }; }
    inline V3 floor3 (V3 a) { return { std::floor (a.x), std::floor (a.y), std::floor (a.z) }; }
    inline V3 abs3 (V3 a) { return { std::abs (a.x), std::abs (a.y), std::abs (a.z) }; }
    inline float clampf (float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
    inline float mixf (float a, float b, float t) { return a + (b - a) * t; }
    inline V3 mix3 (V3 a, V3 b, float t) { return a + (b - a) * t; }
    inline V3 reflect (V3 i, V3 n) { return i - n * (2.0f * dot (n, i)); }
    inline float stepf (float edge, float x) { return x < edge ? 0.0f : 1.0f; }
    inline float smoothstep (float a, float b, float x) { const float t = clampf ((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
    inline void rot (float& x, float& y, float a) { const float c = std::cos (a), s = std::sin (a); const float nx = c * x - s * y; y = s * x + c * y; x = nx; }

    float hash12 (float px, float py)
    {
        V3 p3 (fract (px * 0.1031f), fract (py * 0.1031f), fract (px * 0.1031f));
        const float d = dot (p3, V3 (p3.y + 33.33f, p3.z + 33.33f, p3.x + 33.33f));
        p3 += V3 (d);
        return fract ((p3.x + p3.y) * p3.z);
    }

    float hash13 (V3 p)
    {
        V3 p3 (fract (p.x * 0.1031f), fract (p.y * 0.1031f), fract (p.z * 0.1031f));
        const float d = dot (p3, V3 (p3.z + 31.32f, p3.y + 31.32f, p3.x + 31.32f));
        p3 += V3 (d);
        return fract ((p3.x + p3.y) * p3.z);
    }

    V3 hash33 (V3 p)
    {
        p = fract3 (p * V3 (0.1031f, 0.1030f, 0.0973f));
        const float d = dot (p, V3 (p.y + 33.33f, p.x + 33.33f, p.z + 33.33f));
        p += V3 (d);
        return fract3 (V3 ((p.x + p.y) * p.z, (p.x + p.x) * p.y, (p.y + p.x) * p.x));
    }

    float vnoise (V3 p)
    {
        const V3 i = floor3 (p);
        V3 f = fract3 (p);
        f = f * f * (V3 (3.0f) - f * 2.0f);
        const float a = mixf (hash13 (i), hash13 (i + V3 (1, 0, 0)), f.x);
        const float b = mixf (hash13 (i + V3 (0, 1, 0)), hash13 (i + V3 (1, 1, 0)), f.x);
        const float c = mixf (hash13 (i + V3 (0, 0, 1)), hash13 (i + V3 (1, 0, 1)), f.x);
        const float d = mixf (hash13 (i + V3 (0, 1, 1)), hash13 (i + V3 (1, 1, 1)), f.x);
        return mixf (mixf (a, b, f.y), mixf (c, d, f.y), f.z);
    }

    void cells (V3 p, float& dist, float& id)
    {
        const V3 i = floor3 (p), f = fract3 (p);
        const V3 base (stepf (0.5f, f.x) - 1.0f, stepf (0.5f, f.y) - 1.0f, stepf (0.5f, f.z) - 1.0f);
        float best = 8.0f;
        id = 0.0f;
        for (int k = 0; k < 8; ++k)
        {
            const V3 g = base + V3 ((float) (k & 1), (float) ((k >> 1) & 1), (float) ((k >> 2) & 1));
            const V3 h = hash33 (i + g);
            const V3 r = g + V3 (0.25f) + h * 0.5f - f;
            const float d = dot (r, r);
            if (d < best) { best = d; id = h.z; }
        }
        dist = std::sqrt (best);
    }

    float smin (float a, float b, float k)
    {
        const float h = clampf (0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
        return mixf (b, a, h) - k * h * (1.0f - h);
    }

    struct Ctx
    {
        const Scene& s;
        V3 accent, fxMix, ghostCol, mistCol, shardCol;

        float ballDist (const Vec4& b, const Vec4& sh, V3 p) const
        {
            const V3 v = (p - V3 (b)) / V3 (sh);
            float len = length (v);
            if (s.crystal + s.facets > 0.001f)
            {
                const V3 a = abs3 (v);
                const float cube = std::max (a.x, std::max (a.y, a.z)) * 1.08f;
                const float gem = std::max (cube * 0.93f, (a.x + a.y + a.z) * 0.64f);
                len = mixf (len, cube, s.crystal);
                len = mixf (len, gem, s.facets);
            }
            return (len - b[3]) * std::min (sh[0], std::min (sh[1], sh[2]));
        }

        V3 warp (V3 p) const
        {
            const float t = s.time;
            p.y = -1.0f + (p.y + 1.0f) * (1.0f + 0.9f * s.heavy);
            p.x /= 1.0f + 0.35f * s.heavy; p.z /= 1.0f + 0.35f * s.heavy;
            p.y *= 1.0f + 0.45f * s.squash;
            p.x /= 1.0f + 0.75f * s.laminar;
            p.x += s.laminar * 0.07f * std::sin (p.y * 16.0f + t * 1.5f);
            rot (p.x, p.z, s.reverse * 1.8f * p.y);
            const float cw = s.warp;
            if (cw > 0.0f)
            {
                const V3 d (std::sin (p.y * 2.1f + t * 0.71f + std::sin (p.z * 1.3f + t * 0.43f)),
                            std::sin (p.z * 1.9f - t * 0.63f + std::sin (p.x * 1.7f - t * 0.29f)),
                            std::sin (p.x * 2.3f + t * 0.52f + std::sin (p.y * 1.1f - t * 0.37f)));
                p = p + d * (cw * 0.13f);
            }
            p.x += s.wow * 0.14f * std::sin (p.y * 1.8f + t * 0.9f);
            p.y += s.wow * 0.07f * std::sin (p.x * 1.4f - t * 0.7f);
            return p;
        }

        float field (V3 p) const
        {
            float d = 10.0f;
            for (int i = 0; i < s.ballCount; ++i)
                if (s.balls[(size_t) i][3] > 0.001f) d = smin (d, ballDist (s.balls[(size_t) i], s.ballShape[(size_t) i], p), s.smoothK);
            if (s.bridge > 0.001f)
            {
                const V3 a (s.poles[0]);
                const V3 ba = V3 (s.poles[1]) - a;
                const V3 pa = p - a;
                const float h = clampf (dot (pa, ba) / std::max (dot (ba, ba), 0.0001f), 0.0f, 1.0f);
                const float r = s.bridge * (0.45f + 2.2f * (h - 0.5f) * (h - 0.5f));
                d = smin (d, length (pa - ba * h) - r, 0.12f);
            }
            return d;
        }

        float shardsDist (V3 p, float d) const
        {
            for (int i = 0; i < s.shardCount; ++i)
            {
                const auto& sh = s.shards[(size_t) i];
                if (sh[3] <= 0.001f || length (p - V3 (sh)) - 1.7f * sh[3] >= d) continue;
                const auto& cs = s.shardRot[(size_t) i];
                V3 q = p - V3 (sh);
                { const float nx = cs[0] * q.x - cs[1] * q.z; q.z = cs[1] * q.x + cs[0] * q.z; q.x = nx; }
                { const float nx = cs[2] * q.x - cs[3] * q.y; q.y = cs[3] * q.x + cs[2] * q.y; q.x = nx; }
                q.y *= 0.62f;
                const V3 aq = abs3 (q);
                d = std::min (d, (aq.x + aq.y + aq.z - sh[3]) * 0.5f);
            }
            return d;
        }

        float map (V3 p, float& mat) const
        {
            const V3 w = warp (p);
            float d = field (w);
            const float t = s.time;
            const float calm = (1.0f - 0.65f * s.tension) * (1.0f - s.freeze);
            if (d < 1.0f)
            {
                d += calm * s.mid * 0.07f * std::sin (2.7f * w.x + t * 1.3f) * std::sin (2.3f * w.y - t * 1.1f) * std::sin (2.9f * w.z + t * 0.7f);
                d += calm * (1.0f + 1.5f * s.light) * s.high * 0.016f * std::sin (17.0f * w.x + t * 9.0f) * std::sin (15.0f * w.y + t * 7.0f) * std::sin (13.0f * w.z + t * 5.0f);
                if (s.light > 0.001f) d += s.light * 0.025f * std::sin (9.0f * w.x + t * 11.0f) * std::sin (8.0f * w.y - t * 9.0f) * std::sin (10.0f * w.z + t * 13.0f);
                if (s.heat > 0.001f) d += s.heat * 0.02f * std::sin (7.0f * w.x + t * 3.0f) * std::sin (6.0f * w.y + t * 2.5f) * std::sin (7.0f * w.z + t * 2.0f);
            }

            if (d < 0.4f + 0.5f * s.spikes)
            {
                if (s.bubbles > 0.001f)
                {
                    float cd, cid;
                    cells (w * 4.2f + V3 (0.0f, -t * 0.7f, 0.0f), cd, cid);
                    const float ph = fract (cid * 5.3f + t * (0.6f + 0.6f * s.level));
                    const float blister = smoothstep (0.12f + 0.3f * ph, 0.0f, cd);
                    d -= s.bubbles * 0.12f * blister * blister * std::sin (3.14159f * ph);
                }
                if (s.spikes > 0.001f)
                {
                    V3 cen (s.balls[0]);
                    float best = s.balls[0][3] > 0.001f ? length (w - cen) - s.balls[0][3] : 99.0f;
                    for (int k = 0; k < 2; ++k)
                    {
                        const auto& b = s.poles[(size_t) k];
                        if (b[3] <= 0.001f) continue;
                        const float dk = length (w - V3 (b)) - b[3];
                        if (dk < best) { best = dk; cen = V3 (b); }
                    }
                    const V3 dir = normalize (w - cen + V3 (0.0001f));
                    float cd, cid;
                    cells (dir * 4.6f + V3 (0.0f, 0.0f, t * 0.03f), cd, cid);
                    const float cone = std::max (1.0f - cd * 2.4f, 0.0f);
                    d -= s.spikes * (0.12f + 0.3f * s.high + 0.12f * s.level) * cone * cone * cone;
                    const float ridge = 1.0f - std::abs (std::sin (3.1f * w.x + 2.3f * w.y + t * 0.6f));
                    d -= s.spikes * 0.05f * ridge * ridge * ridge;
                }
                if (s.facets > 0.001f)
                    d += s.facets * 0.045f * ((fract (w.y * 6.0f + 0.5f) - 0.5f) + 0.6f * (fract (w.x * 5.0f + 0.5f) - 0.5f));
                if (s.pores > 0.001f)
                {
                    float cd, cid;
                    cells (w * 8.5f, cd, cid);
                    d += s.pores * 0.045f * smoothstep (0.3f, 0.0f, cd);
                    d += s.pores * 0.012f * (vnoise (w * 38.0f) - 0.5f);
                }
            }

            mat = 0.0f;
            const float sh = shardsDist (p, d);
            if (sh < d) { d = sh; mat = 1.0f; }
            return d;
        }

        float map (V3 p) const { float m; return map (p, m); }

        float mist (V3 p) const
        {
            const float t = s.time * (1.0f - s.mistFrozen);
            const float n = vnoise (p * 2.3f + V3 (0.0f, t * 0.25f, t * 0.15f)) * 0.65f + vnoise (p * 5.1f - V3 (t * 0.2f, 0.0f, 0.0f)) * 0.35f;
            return mixf (n, smoothstep (0.52f, 0.56f, n) * 1.4f, s.mistFrozen);
        }

        V3 pixel (float fx, float fy, float rx, float ry, float* matterLuma = nullptr) const
        {
            float ux = (fx - 0.5f * rx) / ry, uy = (fy - 0.5f * ry) / ry;
            rot (ux, uy, s.sway * 0.12f);

            const V3 ro (0.0f, 0.0f, -4.2f);
            const V3 rd = normalize (V3 (ux * 0.62f, uy * 0.62f, 1.0f));
            const V3 ghostWhite (0.90f, 0.93f, 1.0f);
            const V3 glowCol = mix3 (mix3 (accent * 0.5f, ghostWhite, s.brightness), fxMix, s.fxPresence * 0.7f);

            V3 col (0.0015f, 0.0015f, 0.0024f);
            col += glowCol * (0.02f * std::exp (-3.0f * (ux * ux + uy * uy)));

            float t = 0.0f, minD = 100.0f, mistAcc = 0.0f, ghostAcc = 0.0f, mat = 0.0f;
            bool hit = false;
            const bool volume = s.fog > 0.001f || s.ghostGlow > 0.001f;
            const float soft = 1.0f + 3.0f * s.fog;
            const float stepFactor = 0.75f - 0.3f * std::max (s.spikes, s.facets) - 0.12f * std::max (s.bubbles, s.pores) - 0.1f * s.laminar;
            const float bb = dot (ro, rd);
            const float disc = bb * bb - (dot (ro, ro) - 3.4f * 3.4f);
            if (disc > 0.0f)
            {
                t = std::max (0.0f, -bb - std::sqrt (disc));
                const float tMax = -bb + std::sqrt (disc);
                const float maxSteps = 56.0f + 64.0f * s.quality;
                const float volumeStep = 0.2f + 0.2f * (1.0f - s.quality);
                for (int i = 0; i < 120; ++i)
                {
                    if ((float) i >= maxSteps) break;
                    const V3 p = ro + rd * t;
                    float m;
                    const float d = map (p, m);
                    minD = std::min (minD, d);
                    if (d < 0.0015f * t * soft) { hit = true; mat = m; break; }
                    float stepLen = d * stepFactor;
                    if (volume && d < 0.9f)
                    {
                        stepLen = std::min (stepLen, volumeStep);
                        if (s.fog > 0.001f) mistAcc += s.fog * mist (p) * std::exp (-std::max (d, 0.0f) * 3.0f) * stepLen;
                        if (s.ghostGlow > 0.001f)
                            for (int g = 0; g < s.ghostCount; ++g)
                            {
                                const auto& gh = s.ghosts[(size_t) g];
                                if (gh[3] > 0.001f)
                                    ghostAcc += (1.0f - 0.22f * (float) g) * std::exp (-std::abs (length (p - V3 (gh)) - gh[3]) * 16.0f) * stepLen;
                            }
                    }
                    t += stepLen;
                    if (t > tMax) break;
                }
            }

            if (hit)
            {
                const V3 p = ro + rd * t;
                const float e = 0.0018f * (1.0f + 4.0f * s.fog);
                const V3 a (e, -e, -e), b (-e, -e, e), cc (-e, e, -e), dd (e, e, e);
                V3 n = normalize (a * map (p + a) + b * map (p + b) + cc * map (p + cc) + dd * map (p + dd));
                const V3 cell = floor3 (p * 140.0f);
                if (s.frost > 0.001f)
                {
                    const V3 g (hash13 (cell) - 0.5f, hash13 (cell + V3 (17.0f)) - 0.5f, hash13 (cell + V3 (41.0f)) - 0.5f);
                    n = normalize (n + g * (s.frost * 0.55f));
                }
                const V3 v = -rd;
                const float ndv = clampf (dot (n, v), 0.0f, 1.0f);
                const float fres = 0.04f + 0.96f * std::pow (1.0f - ndv, 5.0f);
                const V3 r = reflect (rd, n);

                V3 veinCol (1.0f), rimCol (1.0f);
                float veinAmt = 0.0f, pres = 0.0f;
                if (s.fxPresence > 0.001f)
                {
                    V3 acc, accRim;
                    float wsum = 0.0f, wRim = 0.0f;
                    const V3 q = p - V3 (s.balls[0]);
                    for (int i = 0; i < numFx; ++i)
                    {
                        const auto& f = s.fx[(size_t) i];
                        if (f[3] <= 0.001f) continue;
                        const float fi = (float) i;
                        const V3 dir = normalize (V3 (std::sin (fi * 2.4f + 1.0f), std::cos (fi * 1.7f + 0.3f), std::sin (fi * 3.1f + 2.0f)));
                        const float sv = std::sin (dot (q, dir) * 3.4f + 1.6f * std::sin (dot (V3 (q.y, q.z, q.x), V3 (dir.z, dir.x, dir.y)) * 2.3f + s.time * 0.5f + fi)
                                                   + s.time * (0.35f + 0.05f * fi) + fi * 1.9f);
                        const float vein = smoothstep (0.35f, 0.95f, sv) * f[3];
                        const float w = std::exp (12.0f * vein);
                        acc += V3 (f) * w;
                        wsum += w;
                        veinAmt = std::max (veinAmt, vein);
                        const float layer = s.fxLayer[(size_t) i];
                        const float wr = std::exp (8.0f * f[3] * (0.2f + layer * layer));
                        accRim += V3 (f) * wr;
                        wRim += wr;
                    }
                    veinCol = acc * (1.0f / std::max (wsum, 0.0001f));
                    rimCol = accRim * (1.0f / std::max (wRim, 0.0001f));
                    pres = s.fxPresence;
                }
                {
                    const V3 wp = warp (p);
                    V3 bc;
                    float bs = 0.0f, bw = 0.0f;
                    for (int i = 0; i < s.ballCount; ++i)
                    {
                        const auto& bl = s.balls[(size_t) i];
                        if (bl[3] <= 0.001f) continue;
                        const float k = std::exp (-std::max (ballDist (bl, s.ballShape[(size_t) i], wp), 0.0f) * 12.0f);
                        const auto& c = s.ballColour[(size_t) i];
                        bc += V3 (c) * (c[3] * k);
                        bs += c[3] * k;
                        bw += k;
                    }
                    if (bs > 0.001f)
                    {
                        const float m = clampf (bs / std::max (bw, 0.0001f), 0.0f, 1.0f);
                        veinCol = mix3 (veinCol, bc * (1.0f / bs), m);
                        veinAmt = std::max (veinAmt, m * 0.85f);
                        pres = std::max (pres, m);
                    }
                }
                if (mat > 0.5f) { veinCol = shardCol; rimCol = shardCol; veinAmt = 0.9f; pres = 1.0f; }

                const float br = s.brightness;
                const V3 ghostWhite (0.90f, 0.93f, 1.0f);
                const float film = ndv * 1.7f + 0.3f * std::sin (dot (p, V3 (2.1f, 1.7f, 1.3f)) + s.time * 0.35f) + s.level * 0.6f + s.heat * 0.4f;
                const V3 irid (0.5f + 0.5f * std::cos (6.28318f * film), 0.5f + 0.5f * std::cos (6.28318f * (film + 0.33f)),
                               0.5f + 0.5f * std::cos (6.28318f * (film + 0.67f)));
                const V3 obsidian = V3 (0.010f, 0.010f, 0.013f) + accent * 0.012f;
                const V3 body = mix3 (obsidian, ghostWhite, br);
                V3 refl = mix3 (V3 (0.62f, 0.64f, 0.7f), V3 (1.0f), br);
                refl = mix3 (refl, irid, s.iridescence * 0.6f);

                const V3 L1 = normalize (V3 (-0.55f, 0.75f, -0.45f));
                const V3 L2 = normalize (V3 (0.85f, 0.15f, -0.35f));
                const float r1 = dot (r, L1), r2 = dot (r, L2);
                const float env = 0.01f + 0.05f * std::max (r.y, 0.0f) + 0.6f * std::pow (std::max (r1, 0.0f), 8.0f) + 2.5f * smoothstep (0.93f, 0.97f, r1)
                                + 0.25f * std::pow (std::max (r2, 0.0f), 12.0f) + 0.8f * smoothstep (0.95f, 0.985f, r2);

                V3 c (0.002f, 0.002f, 0.004f);
                c += body * ((0.03f + 0.2f * s.level) * std::pow (ndv, 3.0f));
                c += refl * (env * fres * mixf (2.0f, 3.4f, br));
                c += refl * (std::pow (1.0f - ndv, 3.0f) * mixf (0.12f, 0.7f, br));
                c += ghostWhite * (br * (0.05f + 0.45f * s.level + 0.25f * s.tension) * std::pow (ndv, 1.4f));
                const float sp = smoothstep (0.985f + 0.008f * s.tension, 0.995f, r1) * 4.0f + smoothstep (0.99f, 0.997f, r2) * 2.0f;
                c += V3 (sp * (1.0f - 0.6f * s.frost) * (1.0f + s.tension) * mixf (0.7f, 1.6f, br));
                const V3 cBase = c;   // the material alone
                if (pres > 0.001f)
                {
                    c += veinCol * (veinAmt * (0.16f + 0.6f * s.level + 0.2f * s.tension) * mixf (1.0f, 0.55f, br));
                    c = mix3 (c, c * (V3 (0.3f) + veinCol * 1.2f), veinAmt * 0.5f * br);
                    c += rimCol * (pres * std::pow (1.0f - ndv, 2.2f) * 0.85f);
                }
                c += V3 (1.0f, 0.42f, 0.12f) * (s.heat * (0.02f + 0.7f * std::pow (1.0f - ndv, 3.0f)) * (0.5f + s.level));
                c += mix3 (body, V3 (0.5f), 0.5f) * (s.frost * 0.05f * (0.3f + 0.7f * std::max (dot (n, L1), 0.0f)));
                if (hash13 (cell + V3 (7.0f)) > 0.994f) c += V3 (0.5f * s.frost * std::max (dot (n, L1), 0.0f));
                c = mix3 (c, c * V3 (0.8f, 0.95f, 1.15f) + V3 (0.03f, 0.05f, 0.08f) * (0.3f + fres), s.freeze * 0.7f);
                if (mat > 0.5f) c += shardCol * (0.2f + 0.8f * fres);
                const float dissolve = s.fog * smoothstep (0.6f, 0.0f, ndv);
                c = mix3 (c, mistCol * 0.22f + c * 0.25f, dissolve * 0.85f);
                // Tint, then rescale to the base (as in the shader).
                const float yBase = 0.2126f * cBase.x + 0.7152f * cBase.y + 0.0722f * cBase.z;
                const float yNow = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
                const float yLimit = yBase * 1.15f + 0.002f;
                if (yNow > yLimit) c = c * (yLimit / yNow);
                col = c;
            }

            const float halo = std::exp (-std::max (minD, 0.0f) * 5.0f);
            const float around = mixf (0.35f, 1.0f, s.brightness);   // halo, mist and ghosts glow less around dark matter
            if (! hit) col += glowCol * (halo * (0.035f + 0.22f * s.brightness + 0.4f * s.fog) * around);
            col += mistCol * (mistAcc * (0.8f + 1.4f * s.mistFrozen) * around);
            if (s.mistFrozen > 0.001f && mistAcc > 0.02f && hash12 (std::floor (fx * 0.5f), std::floor (fy * 0.5f)) > 0.985f)
                col += V3 (0.6f * s.mistFrozen * std::min (mistAcc * 4.0f, 1.0f) * around);
            col += ghostCol * (ghostAcc * s.ghostGlow * 1.6f * around);

            for (int i = 0; i < s.sparkCount; ++i)
            {
                const auto& sp = s.sparks[(size_t) i];
                if (sp[3] <= 0.001f) continue;
                const V3 w = V3 (sp) - ro;
                const float tt = dot (w, rd);
                if (tt > 0.0f && (! hit || tt < t))
                {
                    const V3 off = w - rd * tt;
                    col += mix3 (V3 (s.sparkColour[(size_t) i]), V3 (1.0f), 0.45f) * (sp[3] * 0.00035f / (dot (off, off) + 0.00006f));
                }
            }

            col = V3 (1.0f - std::exp (-col.x * 1.15f), 1.0f - std::exp (-col.y * 1.15f), 1.0f - std::exp (-col.z * 1.15f));
            if (matterLuma != nullptr) *matterLuma = hit ? 0.2126f * col.x + 0.7152f * col.y + 0.0722f * col.z : -1.0f;
            col = V3 (std::pow (col.x, 1.0f / 2.2f), std::pow (col.y, 1.0f / 2.2f), std::pow (col.z, 1.0f / 2.2f));

            const float qx = fx / rx, qy = fy / ry;
            const float vx = (qx - 0.5f) * 1.9f, vy = (qy - 0.5f) * (ry / rx) * 1.9f;
            col = col * (1.0f - 0.55f * (vx * vx + vy * vy));

            if (! hit)
            {
                const float arm = 0.016f * ry, th = std::max (0.6f, ry / 640.0f);
                for (int k = 0; k < 3; ++k)
                {
                    const float dx = std::abs (fx - rx * (0.3f + 0.2f * (float) k)), dy = std::abs (fy - ry * 0.16f);
                    const float cross = std::max (stepf (dy, th) * stepf (dx, arm), stepf (dx, th) * stepf (dy, arm));
                    col = mix3 (col, V3 (0.62f, 0.64f, 0.72f), 0.11f * cross);
                }
            }

            col += V3 ((hash12 (fx + fract (s.time * 7.0f) * 193.0f, fy + fract (s.time * 7.0f) * 193.0f) - 0.5f) * 0.02f);
            return col;
        }
    };
}

void renderCpu (const Scene& scene, juce::Image& image, MatterStats* stats)
{
    const Ctx ctx { scene, V3 (scene.accent[0], scene.accent[1], scene.accent[2]),
                    V3 (scene.fxMix[0], scene.fxMix[1], scene.fxMix[2]),
                    V3 (scene.ghostColour[0], scene.ghostColour[1], scene.ghostColour[2]),
                    V3 (scene.mistColour[0], scene.mistColour[1], scene.mistColour[2]),
                    V3 (scene.shardColour[0], scene.shardColour[1], scene.shardColour[2]) };
    const int w = image.getWidth(), h = image.getHeight();
    juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            // gl_FragCoord: pixel centres, y up.
            float luma = -1.0f;
            const V3 c = ctx.pixel ((float) x + 0.5f, (float) (h - 1 - y) + 0.5f, (float) w, (float) h, stats != nullptr ? &luma : nullptr);
            if (stats != nullptr && luma >= 0.0f) { stats->luma += luma; ++stats->hits; }
            data.setPixelColour (x, y, juce::Colour::fromFloatRGBA (clampf (c.x, 0.0f, 1.0f), clampf (c.y, 0.0f, 1.0f), clampf (c.z, 0.0f, 1.0f), 1.0f));
        }
}

} // namespace md::ui::matter
