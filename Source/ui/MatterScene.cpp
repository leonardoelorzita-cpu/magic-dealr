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
uniform vec4 uLook;     // heat, fold, crystal, frost
uniform vec4 uAir;      // fog, iridescence, squash, sway
uniform float uK;
uniform vec4 uBalls[10];
uniform vec4 uSparks[16];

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

float smin (float a, float b, float k)
{
    float h = clamp (0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix (b, a, h) - k * h * (1.0 - h);
}

float field (vec3 p)
{
    p.y *= 1.0 + 0.45 * uAir.z;
    float d = 10.0;
    for (int i = 0; i < 10; i++)
    {
        vec4 b = uBalls[i];
        if (b.w > 0.001)
        {
            vec3 v = p - b.xyz;
            vec3 a = abs (v);
            float len = mix (length (v), max (a.x, max (a.y, a.z)) * 1.08, uLook.z);
            d = smin (d, len - b.w, uK);
        }
    }
    return d;
}

float map (vec3 p)
{
    float d = field (p);
    float t = uTime;
    d += uBands.y * 0.07 * sin (2.7 * p.x + t * 1.3) * sin (2.3 * p.y - t * 1.1) * sin (2.9 * p.z + t * 0.7);
    d += uBands.z * 0.016 * sin (17.0 * p.x + t * 9.0) * sin (15.0 * p.y + t * 7.0) * sin (13.0 * p.z + t * 5.0);
    d += uLook.x * 0.03 * sin (7.0 * p.x + t * 3.0) * sin (6.0 * p.y + t * 2.5) * sin (7.0 * p.z + t * 2.0);
    float ridge = 1.0 - abs (sin (3.1 * p.x + 2.3 * p.y + t * 0.6));
    d -= uLook.y * 0.08 * ridge * ridge * ridge;
    return d;
}

void main()
{
    vec2 frag = gl_FragCoord.xy;
    vec2 uv = (frag - 0.5 * uRes) / uRes.y;
    float sw = uAir.w * 0.12;
    uv = vec2 (cos (sw) * uv.x - sin (sw) * uv.y, sin (sw) * uv.x + cos (sw) * uv.y);

    vec3 ro = vec3 (0.0, 0.0, -4.2);
    vec3 rd = normalize (vec3 (uv * 0.62, 1.0));

    vec3 col = vec3 (0.0015, 0.0015, 0.0024);
    col += uAccent * 0.02 * exp (-3.0 * dot (uv, uv));

    float t = 0.0;
    float minD = 100.0;
    bool hit = false;
    float bb = dot (ro, rd);
    float disc = bb * bb - (dot (ro, ro) - 3.2 * 3.2);
    if (disc > 0.0)
    {
        t = max (0.0, -bb - sqrt (disc));
        float tMax = -bb + sqrt (disc);
        for (int i = 0; i < 90; i++)
        {
            vec3 p = ro + rd * t;
            float d = map (p);
            minD = min (minD, d);
            if (d < 0.0015 * t) { hit = true; break; }
            t += d * 0.75;
            if (t > tMax) break;
        }
    }

    if (hit)
    {
        vec3 p = ro + rd * t;
        vec2 e = vec2 (0.0018, -0.0018);
        vec3 n = normalize (e.xyy * map (p + e.xyy) + e.yyx * map (p + e.yyx) + e.yxy * map (p + e.yxy) + e.xxx * map (p + e.xxx));
        vec3 cell = floor (p * 140.0);
        if (uLook.w > 0.001)
        {
            vec3 g = vec3 (hash13 (cell), hash13 (cell + 17.0), hash13 (cell + 41.0)) - 0.5;
            n = normalize (n + g * uLook.w * 0.55);
        }
        vec3 v = -rd;
        float ndv = clamp (dot (n, v), 0.0, 1.0);
        float fres = 0.04 + 0.96 * pow (1.0 - ndv, 5.0);
        vec3 r = reflect (rd, n);

        float film = ndv * 1.7 + 0.3 * sin (dot (p, vec3 (2.1, 1.7, 1.3)) + uTime * 0.35) + uBands.w * 0.6 + uLook.x * 0.4;
        vec3 irid = 0.5 + 0.5 * cos (6.28318 * (film + vec3 (0.0, 0.33, 0.67)));
        vec3 tint = mix (uAccent, irid * 0.85, uAir.y);

        vec3 L1 = normalize (vec3 (-0.55, 0.75, -0.45));
        vec3 L2 = normalize (vec3 (0.85, 0.15, -0.35));
        float r1 = dot (r, L1), r2 = dot (r, L2);
        float env = 0.01 + 0.05 * max (r.y, 0.0) + 0.6 * pow (max (r1, 0.0), 8.0) + 2.5 * smoothstep (0.93, 0.97, r1)
                  + 0.25 * pow (max (r2, 0.0), 12.0) + 0.8 * smoothstep (0.95, 0.985, r2);

        vec3 c = vec3 (0.002, 0.002, 0.004);
        c += uAccent * (0.03 + 0.25 * uBands.w) * pow (ndv, 4.0) * 0.5;
        c += tint * env * fres * 2.6;
        c += tint * 0.35 * pow (1.0 - ndv, 3.0);
        float sp = smoothstep (0.985, 0.995, r1) * 4.0 + smoothstep (0.99, 0.997, r2) * 2.0;
        c += vec3 (1.0) * sp * (1.0 - 0.6 * uLook.w);
        c += vec3 (1.0, 0.42, 0.12) * uLook.x * (0.02 + 0.7 * pow (1.0 - ndv, 3.0)) * (0.5 + uBands.w);
        c += uAccent * uLook.w * 0.05 * (0.3 + 0.7 * max (dot (n, L1), 0.0));
        if (hash13 (cell + 7.0) > 0.994) c += vec3 (0.5) * uLook.w * max (dot (n, L1), 0.0);
        col = c;
    }

    float halo = exp (-max (minD, 0.0) * 5.0);
    if (! hit) col += uAccent * halo * (0.04 + 0.4 * uAir.x);
    col += uAccent * uAir.x * 0.08 * exp (-1.2 * dot (uv, uv));

    for (int i = 0; i < 16; i++)
    {
        vec4 s = uSparks[i];
        if (s.w > 0.001)
        {
            vec3 w = s.xyz - ro;
            float tt = dot (w, rd);
            if (tt > 0.0 && (! hit || tt < t))
            {
                vec3 off = w - rd * tt;
                col += mix (uAccent, vec3 (1.0), 0.6) * s.w * 0.00035 / (dot (off, off) + 0.00006);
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
        V3 operator+ (V3 o) const { return { x + o.x, y + o.y, z + o.z }; }
        V3 operator- (V3 o) const { return { x - o.x, y - o.y, z - o.z }; }
        V3 operator* (V3 o) const { return { x * o.x, y * o.y, z * o.z }; }
        V3 operator* (float s) const { return { x * s, y * s, z * s }; }
        V3 operator- () const { return { -x, -y, -z }; }
        V3& operator+= (V3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    };
    inline float dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline float length (V3 a) { return std::sqrt (dot (a, a)); }
    inline V3 normalize (V3 a) { const float l = length (a); return l > 1.0e-9f ? a * (1.0f / l) : a; }
    inline float fract (float x) { return x - std::floor (x); }
    inline float clampf (float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
    inline float mixf (float a, float b, float t) { return a + (b - a) * t; }
    inline V3 mix3 (V3 a, V3 b, float t) { return a + (b - a) * t; }
    inline V3 reflect (V3 i, V3 n) { return i - n * (2.0f * dot (n, i)); }
    inline float stepf (float edge, float x) { return x < edge ? 0.0f : 1.0f; }
    inline float smoothstep (float a, float b, float x) { const float t = clampf ((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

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

    float smin (float a, float b, float k)
    {
        const float h = clampf (0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
        return mixf (b, a, h) - k * h * (1.0f - h);
    }

    struct Ctx
    {
        const Scene& s;
        V3 accent;

        float field (V3 p) const
        {
            p.y *= 1.0f + 0.45f * s.squash;
            float d = 10.0f;
            for (const auto& b : s.balls)
            {
                if (b[3] <= 0.001f) continue;
                const V3 v = p - V3 (b[0], b[1], b[2]);
                const float m = std::max (std::abs (v.x), std::max (std::abs (v.y), std::abs (v.z))) * 1.08f;
                const float len = mixf (length (v), m, s.crystal);
                d = smin (d, len - b[3], s.smoothK);
            }
            return d;
        }

        float map (V3 p) const
        {
            float d = field (p);
            const float t = s.time;
            d += s.mid * 0.07f * std::sin (2.7f * p.x + t * 1.3f) * std::sin (2.3f * p.y - t * 1.1f) * std::sin (2.9f * p.z + t * 0.7f);
            d += s.high * 0.016f * std::sin (17.0f * p.x + t * 9.0f) * std::sin (15.0f * p.y + t * 7.0f) * std::sin (13.0f * p.z + t * 5.0f);
            d += s.heat * 0.03f * std::sin (7.0f * p.x + t * 3.0f) * std::sin (6.0f * p.y + t * 2.5f) * std::sin (7.0f * p.z + t * 2.0f);
            const float ridge = 1.0f - std::abs (std::sin (3.1f * p.x + 2.3f * p.y + t * 0.6f));
            d -= s.fold * 0.08f * ridge * ridge * ridge;
            return d;
        }

        V3 pixel (float fx, float fy, float rx, float ry) const
        {
            float ux = (fx - 0.5f * rx) / ry, uy = (fy - 0.5f * ry) / ry;
            const float sw = s.sway * 0.12f;
            const float cs = std::cos (sw), sn = std::sin (sw);
            const float tx = cs * ux - sn * uy, ty = sn * ux + cs * uy;
            ux = tx; uy = ty;

            const V3 ro (0.0f, 0.0f, -4.2f);
            const V3 rd = normalize (V3 (ux * 0.62f, uy * 0.62f, 1.0f));

            V3 col (0.0015f, 0.0015f, 0.0024f);
            col += accent * (0.02f * std::exp (-3.0f * (ux * ux + uy * uy)));

            float t = 0.0f, minD = 100.0f;
            bool hit = false;
            const float bb = dot (ro, rd);
            const float disc = bb * bb - (dot (ro, ro) - 3.2f * 3.2f);
            if (disc > 0.0f)
            {
                t = std::max (0.0f, -bb - std::sqrt (disc));
                const float tMax = -bb + std::sqrt (disc);
                for (int i = 0; i < 90; ++i)
                {
                    const float d = map (ro + rd * t);
                    minD = std::min (minD, d);
                    if (d < 0.0015f * t) { hit = true; break; }
                    t += d * 0.75f;
                    if (t > tMax) break;
                }
            }

            if (hit)
            {
                const V3 p = ro + rd * t;
                const float e = 0.0018f;
                const V3 a (e, -e, -e), b (-e, -e, e), cc (-e, e, -e), dd (e, e, e);
                V3 n = normalize (a * map (p + a) + b * map (p + b) + cc * map (p + cc) + dd * map (p + dd));
                const V3 cell (std::floor (p.x * 140.0f), std::floor (p.y * 140.0f), std::floor (p.z * 140.0f));
                if (s.frost > 0.001f)
                {
                    const V3 g (hash13 (cell) - 0.5f, hash13 (cell + V3 (17.0f)) - 0.5f, hash13 (cell + V3 (41.0f)) - 0.5f);
                    n = normalize (n + g * (s.frost * 0.55f));
                }
                const V3 v = -rd;
                const float ndv = clampf (dot (n, v), 0.0f, 1.0f);
                const float fres = 0.04f + 0.96f * std::pow (1.0f - ndv, 5.0f);
                const V3 r = reflect (rd, n);

                const float film = ndv * 1.7f + 0.3f * std::sin (dot (p, V3 (2.1f, 1.7f, 1.3f)) + s.time * 0.35f) + s.level * 0.6f + s.heat * 0.4f;
                const V3 irid (0.5f + 0.5f * std::cos (6.28318f * film), 0.5f + 0.5f * std::cos (6.28318f * (film + 0.33f)),
                               0.5f + 0.5f * std::cos (6.28318f * (film + 0.67f)));
                const V3 tint = mix3 (accent, irid * 0.85f, s.iridescence);

                const V3 L1 = normalize (V3 (-0.55f, 0.75f, -0.45f));
                const V3 L2 = normalize (V3 (0.85f, 0.15f, -0.35f));
                const float r1 = dot (r, L1), r2 = dot (r, L2);
                const float env = 0.01f + 0.05f * std::max (r.y, 0.0f) + 0.6f * std::pow (std::max (r1, 0.0f), 8.0f) + 2.5f * smoothstep (0.93f, 0.97f, r1)
                                + 0.25f * std::pow (std::max (r2, 0.0f), 12.0f) + 0.8f * smoothstep (0.95f, 0.985f, r2);

                V3 c (0.002f, 0.002f, 0.004f);
                c += accent * ((0.03f + 0.25f * s.level) * std::pow (ndv, 4.0f) * 0.5f);
                c += tint * (env * fres * 2.6f);
                c += tint * (0.35f * std::pow (1.0f - ndv, 3.0f));
                const float sp = smoothstep (0.985f, 0.995f, r1) * 4.0f + smoothstep (0.99f, 0.997f, r2) * 2.0f;
                c += V3 (sp * (1.0f - 0.6f * s.frost));
                c += V3 (1.0f, 0.42f, 0.12f) * (s.heat * (0.02f + 0.7f * std::pow (1.0f - ndv, 3.0f)) * (0.5f + s.level));
                c += accent * (s.frost * 0.05f * (0.3f + 0.7f * std::max (dot (n, L1), 0.0f)));
                if (hash13 (cell + V3 (7.0f)) > 0.994f) c += V3 (0.5f * s.frost * std::max (dot (n, L1), 0.0f));
                col = c;
            }

            const float halo = std::exp (-std::max (minD, 0.0f) * 5.0f);
            if (! hit) col += accent * (halo * (0.04f + 0.4f * s.fog));
            col += accent * (s.fog * 0.08f * std::exp (-1.2f * (ux * ux + uy * uy)));

            for (const auto& sp : s.sparks)
            {
                if (sp[3] <= 0.001f) continue;
                const V3 w = V3 (sp[0], sp[1], sp[2]) - ro;
                const float tt = dot (w, rd);
                if (tt > 0.0f && (! hit || tt < t))
                {
                    const V3 off = w - rd * tt;
                    col += mix3 (accent, V3 (1.0f), 0.6f) * (sp[3] * 0.00035f / (dot (off, off) + 0.00006f));
                }
            }

            col = V3 (1.0f - std::exp (-col.x * 1.15f), 1.0f - std::exp (-col.y * 1.15f), 1.0f - std::exp (-col.z * 1.15f));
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

void renderCpu (const Scene& scene, juce::Image& image)
{
    const Ctx ctx { scene, V3 (scene.accent[0], scene.accent[1], scene.accent[2]) };
    const int w = image.getWidth(), h = image.getHeight();
    juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            // gl_FragCoord: pixel centres, y up.
            const V3 c = ctx.pixel ((float) x + 0.5f, (float) (h - 1 - y) + 0.5f, (float) w, (float) h);
            data.setPixelColour (x, y, juce::Colour::fromFloatRGBA (clampf (c.x, 0.0f, 1.0f), clampf (c.y, 0.0f, 1.0f), clampf (c.z, 0.0f, 1.0f), 1.0f));
        }
}

} // namespace md::ui::matter
