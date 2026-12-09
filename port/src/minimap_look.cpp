// The minimap's old monitor (MINIMAP SCREEN): the map as a lit model, slightly curved, its colours faded, fine scanlines,
// dark corners under the glass, and a faint radar sweep that lights the icons as it passes. Also the icons' beads and glows.
#include "minimap_internal.hpp"
#if defined(GTA2_PORT_SDL)
#include "settings.hpp"
#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

namespace PortMinimap
{
namespace
{
const f32 kPi = 3.14159265f;
const s32 kGlassSize = 96;
// The sweep: a turn in this many seconds, its trail this wide, at this strength.
const f32 kSweepSeconds = 2.4f;
const f32 kSweepTrail = 1.9f;
const f32 kSweepStrength = 0.4f;
const f32 kScreenLens = 0.15f;

f32 sSweep; // the beam, radians clockwise from north

f32 Clamp01(f32 v)
{
    return fminf(fmaxf(v, 0.0f), 1.0f);
}

f32 Smooth(f32 a, f32 b, f32 v)
{
    const f32 t = Clamp01((v - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

// Each texel's height in levels, sea and empty blocks at the ground's.
std::vector<f32> TexelHeights()
{
    std::vector<f32> h(static_cast<size_t>(kMapTexels) * kMapTexels);
    for (s32 y = 0; y < kMapTexels; y++)
    {
        for (s32 x = 0; x < kMapTexels; x++)
        {
            const s32 bx = x / kTexelsPerBlock, by = y / kTexelsPerBlock;
            const s8 level = sHeights[by][bx];
            h[static_cast<size_t>(y) * kMapTexels + x] = sWater[by][bx] ? 1.0f : static_cast<f32>(level < 2 ? 2 : level);
        }
    }
    return h;
}

// A box blur of radius r, rows then columns.
std::vector<f32> Blur(const std::vector<f32>& in, s32 r)
{
    const s32 n = kMapTexels;
    std::vector<f32> tmp(in.size()), out(in.size());
    for (s32 pass = 0; pass < 2; pass++)
    {
        const std::vector<f32>& src = pass ? tmp : in;
        std::vector<f32>& dst = pass ? out : tmp;
        for (s32 a = 0; a < n; a++)
        {
            f32 sum = 0;
            const auto at = [&](s32 b) {
                b = b < 0 ? 0 : (b >= n ? n - 1 : b);
                return pass ? src[static_cast<size_t>(b) * n + a] : src[static_cast<size_t>(a) * n + b];
            };
            for (s32 b = -r; b <= r; b++)
            {
                sum += at(b);
            }
            for (s32 b = 0; b < n; b++)
            {
                (pass ? dst[static_cast<size_t>(b) * n + a] : dst[static_cast<size_t>(a) * n + b]) = sum / (2 * r + 1);
                sum += at(b + r + 1) - at(b - r);
            }
        }
    }
    return out;
}

f32 Channel(u32 c, s32 k)
{
    return ((c >> (8 * k)) & 0xFF) / 255.0f;
}

// The city as a lit model on an old monitor: roof edges bevelled and lit from the top left, shadows cast to the bottom
// right, darker where walls meet the ground; its colours a little faded toward a cool green, blacks lifted.
void BuildScreen()
{
    const Picture& map = sPictures[kMapSlot][0];
    Picture& out = sPictures[kScreenSlot][0];
    const std::vector<f32> h = TexelHeights();
    const std::vector<f32> bevel = Blur(h, 1);
    const std::vector<f32> wide = Blur(h, 6);
    const s32 n = kMapTexels;
    out.mWidth = out.mHeight = n;
    out.mPixels.resize(map.mPixels.size());
    // Light from the top left, a little raised; the flat ground lit at 1.
    const f32 lx = -0.55f, ly = -0.55f, lz = 0.63f;
    const f32 hx = lx, hy = ly, hz = lz + 1.0f, hl = sqrtf(hx * hx + hy * hy + hz * hz);
    const f32 flatSpec = powf(hz / hl, 28.0f);
    for (s32 y = 0; y < n; y++)
    {
        for (s32 x = 0; x < n; x++)
        {
            const size_t i = static_cast<size_t>(y) * n + x;
            const auto b = [&](s32 dx, s32 dy) {
                const s32 xx = x + dx < 0 ? 0 : (x + dx >= n ? n - 1 : x + dx);
                const s32 yy = y + dy < 0 ? 0 : (y + dy >= n ? n - 1 : y + dy);
                return bevel[static_cast<size_t>(yy) * n + xx];
            };
            const f32 nx = (b(-1, 0) - b(1, 0)) * 1.3f, ny = (b(0, -1) - b(0, 1)) * 1.3f;
            const f32 nl = sqrtf(nx * nx + ny * ny + 1.0f);
            const f32 diffuse = fmaxf((nx * lx + ny * ly + lz) / nl, 0.0f) / lz;
            const f32 spec = fmaxf(powf(fmaxf((nx * hx + ny * hy + hz) / (nl * hl), 0.0f), 28.0f) - flatSpec, 0.0f);
            // What stands higher to the top left shades this texel, the further the more it must rise.
            f32 shadow = 0.0f;
            for (s32 k = 1; k <= 14 && x >= k && y >= k; k++)
            {
                shadow = fmaxf(shadow, Clamp01((h[i - static_cast<size_t>(k) * (n + 1)] - h[i] - k * 0.3f) * 1.5f));
            }
            const f32 occlusion = Clamp01((wide[i] - h[i]) * 0.22f);
            const f32 light = (0.6f + 0.4f * diffuse) * (1.0f - 0.38f * shadow) * (1.0f - occlusion);
            const u32 c = map.mPixels[i];
            const f32 red = Channel(c, 0) * light + spec * 0.55f, green = Channel(c, 1) * light + spec * 0.5f;
            const f32 blue = Channel(c, 2) * light + spec * 0.4f;
            const f32 lum = 0.3f * red + 0.55f * green + 0.15f * blue;
            const auto tone = [&](f32 v, f32 tint, f32 lift) {
                const f32 mixed = fminf(lum + 0.82f * (v - lum), 1.0f);
                return lift + (1.0f - lift) * tint * mixed / (1.0f + 0.25f * mixed);
            };
            out.mPixels[i] = Rgba(tone(red, 0.97f, 0.03f), tone(green, 1.06f, 0.045f), tone(blue, 1.0f, 0.04f), 1.0f);
        }
    }
    out.mVersion++;
}

// Glass over the map, in the HUD's manner: a soft highlight to the top left with a bright spot, a dark rim inside the
// frame deeper at the bottom right, and a thin glint along that edge. round: in a disc.
void BuildGlass(Slot slot, bool round, f32 rim)
{
    for (s32 s = 0; s < 2; s++)
    {
        Picture& p = sPictures[slot][s];
        const s32 size = kGlassSize * (s + 1);
        p.mWidth = p.mHeight = size;
        p.mPixels.resize(static_cast<size_t>(size) * size);
        for (s32 y = 0; y < size; y++)
        {
            for (s32 x = 0; x < size; x++)
            {
                const f32 u = (x + 0.5f) / size * 2.0f - 1.0f, v = (y + 0.5f) / size * 2.0f - 1.0f;
                const f32 edge = round ? 1.0f - sqrtf(u * u + v * v) : 1.0f - fmaxf(fabsf(u), fabsf(v));
                if (edge < -0.02f)
                {
                    p.mPixels[static_cast<size_t>(y) * size + x] = 0;
                    continue;
                }
                // The highlight: a tilted ellipse toward the top left, and a small spot in it.
                const f32 a = -0.6f, cu = u + 0.32f, cv = v + 0.42f;
                const f32 eu = (cu * cosf(a) - cv * sinf(a)) / 0.78f, ev = (cu * sinf(a) + cv * cosf(a)) / 0.36f;
                const f32 band = 0.13f * (1.0f - Smooth(0.55f, 1.0f, sqrtf(eu * eu + ev * ev)));
                const f32 su = u + 0.55f, sv = v + 0.6f;
                const f32 spot = 0.22f * (1.0f - Smooth(0.0f, 0.1f, sqrtf(su * su + sv * sv)));
                const f32 glint = 0.3f * (1.0f - Smooth(0.0f, 0.05f, fabsf(edge - 0.035f))) * Smooth(0.2f, 0.9f, (u + v) * 0.5f + 0.5f);
                const f32 white = Clamp01(band + spot + glint);
                // The rim: darker toward the bottom right, where the frame's shadow falls.
                const f32 depth = rim * (1.0f - Smooth(0.0f, 0.2f + 0.1f * (u + v), edge)) * (0.75f + 0.25f * (u + v));
                const f32 dark = Clamp01(depth) * (1.0f - white);
                const f32 alpha = Clamp01(white + dark);
                const f32 grey = alpha > 0.0f ? white / alpha : 0.0f;
                p.mPixels[static_cast<size_t>(y) * size + x] = Rgba(grey, grey, grey * 0.97f, alpha);
            }
        }
        p.mVersion++;
    }
}

// A soft round glow, premultiplied (white times its strength), for the additive glows.
void BuildHalo()
{
    for (s32 s = 0; s < 2; s++)
    {
        Picture& p = sPictures[kHaloSlot][s];
        const s32 size = 16 * (s + 1);
        p.mWidth = p.mHeight = size;
        p.mPixels.resize(static_cast<size_t>(size) * size);
        for (s32 y = 0; y < size; y++)
        {
            for (s32 x = 0; x < size; x++)
            {
                const f32 u = (x + 0.5f) / size * 2.0f - 1.0f, v = (y + 0.5f) / size * 2.0f - 1.0f;
                const f32 r = sqrtf(u * u + v * v);
                const f32 g = r >= 1.0f ? 0.0f : powf(1.0f - r, 2.2f);
                p.mPixels[static_cast<size_t>(y) * size + x] = Rgba(g, g, g, g);
            }
        }
        p.mVersion++;
    }
}

// A small lamp as on the HUD: a bronze ring lit from the top left, a dithered grey cap to tint, and its highlight.
void BuildBead()
{
    static const f32 kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for (s32 s = 0; s < 2; s++)
    {
        Picture& body = sPictures[kBeadSlot][s];
        Picture& shine = sPictures[kBeadShineSlot][s];
        Picture& ring = sPictures[kBeadRimSlot][s];
        const s32 size = 8 * (s + 1);
        for (Picture* p : {&body, &shine, &ring})
        {
            p->mWidth = p->mHeight = size;
            p->mPixels.assign(static_cast<size_t>(size) * size, 0);
        }
        for (s32 y = 0; y < size; y++)
        {
            for (s32 x = 0; x < size; x++)
            {
                const f32 u = (x + 0.5f) / size * 2.0f - 1.0f, v = (y + 0.5f) / size * 2.0f - 1.0f;
                const f32 r = sqrtf(u * u + v * v);
                if (r > 1.05f)
                {
                    continue;
                }
                const u32 hash = (x * 73856093u) ^ (y * 19349663u) ^ (s * 83492791u);
                const f32 grain = ((hash >> 7) % 100) / 100.0f * 0.16f - 0.08f;
                const f32 dither = kBayer[y & 3][x & 3] / 16.0f;
                const size_t i = static_cast<size_t>(y) * size + x;
                if (r > 0.68f)
                {
                    // Bronze to khaki as it faces the light (top left), with a dark outer edge.
                    const f32 lit = Clamp01(0.5f - 0.45f * (u + v) / r + grain) * (r > 0.92f ? 0.45f : 1.0f);
                    const f32 t = floorf(lit * 4.0f + dither) / 4.0f;
                    ring.mPixels[i] = Rgba(0.27f + 0.32f * t, 0.21f + 0.35f * t, 0.14f + 0.32f * t, 1.0f);
                    continue;
                }
                const f32 nu = u / 0.68f, nv = v / 0.68f, nz = sqrtf(fmaxf(1.0f - nu * nu - nv * nv, 0.0f));
                const f32 lit = Clamp01(0.4f + 0.6f * (-0.5f * nu - 0.55f * nv + 0.67f * nz) + grain);
                const f32 shade = floorf(lit * 4.0f + dither) / 4.0f;
                body.mPixels[i] = Rgba(0.25f + 0.75f * shade, 0.25f + 0.75f * shade, 0.25f + 0.75f * shade, 1.0f);
                const f32 du = nu + 0.4f, dv = nv + 0.45f, d = sqrtf(du * du + dv * dv);
                if (d < 0.38f)
                {
                    shine.mPixels[i] = Rgba(1, 0.96f, 0.85f, d < 0.2f ? 0.8f : 0.35f);
                }
            }
        }
        body.mVersion++;
        shine.mVersion++;
        ring.mVersion++;
    }
}

// The art drawn in code, once.
void ReadyArt()
{
    if (!sPictures[kHaloSlot][0].mWidth)
    {
        BuildHalo();
        BuildBead();
        BuildGlass(kGlassSlot, false, 0.95f);
        BuildGlass(kGlassRoundSlot, true, 0.95f);
    }
}

f32 HalfSize(const View& v)
{
    return (v.mHole[2] - v.mHole[0]) / 2;
}

// The map as a mesh through the lens: each vertex shows the world where the lens puts it.
void DrawLensMap(const View& v, Slot slot)
{
    const f32 half = HalfSize(v), k = v.mLens;
    const f32 ppb = v.mPixelsPerBlock;
    const u32 white = Rgba(1, 1, 1, v.mAlpha);
    // The flat offset shown at screen offset (sx, sy): the lens undone.
    const auto vertex = [&](f32 sx, f32 sy, f32* p) {
        const f32 s = sqrtf(sx * sx + sy * sy) / half;
        const f32 f = 1.0f / ((1.0f + k) - k * s);
        p[0] = v.mCentreX + sx;
        p[1] = v.mCentreY + sy;
        p[2] = (v.mPlayerX + sx * f / ppb) / kMapBlocks;
        p[3] = (v.mPlayerY + sy * f / ppb) / kMapBlocks;
    };
    std::vector<f32> xyuv;
    if (v.mRound)
    {
        // Rings round the middle, the last a little past the hole to slide under the frame.
        const s32 kRings = 10, kSides = 48;
        const f32 outer = half + 0.5f * v.mUi;
        for (s32 r = 0; r < kRings; r++)
        {
            const f32 r0 = outer * r / kRings, r1 = outer * (r + 1) / kRings;
            for (s32 i = 0; i < kSides; i++)
            {
                const f32 a0 = 2 * kPi * i / kSides, a1 = 2 * kPi * (i + 1) / kSides;
                const f32 q[4][2] = {{r0 * cosf(a0), r0 * sinf(a0)}, {r1 * cosf(a0), r1 * sinf(a0)}, {r1 * cosf(a1), r1 * sinf(a1)}, {r0 * cosf(a1), r0 * sinf(a1)}};
                for (s32 c : {0, 1, 2, 0, 2, 3})
                {
                    f32 p[4];
                    vertex(q[c][0], q[c][1], p);
                    xyuv.insert(xyuv.end(), p, p + 4);
                }
            }
        }
    }
    else
    {
        const s32 kCells = 16;
        for (s32 j = 0; j < kCells; j++)
        {
            for (s32 i = 0; i < kCells; i++)
            {
                const f32 x0 = -half + 2 * half * i / kCells, x1 = -half + 2 * half * (i + 1) / kCells;
                const f32 y0 = -half + 2 * half * j / kCells, y1 = -half + 2 * half * (j + 1) / kCells;
                const f32 q[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
                for (s32 c : {0, 1, 2, 0, 2, 3})
                {
                    f32 p[4];
                    vertex(q[c][0], q[c][1], p);
                    xyuv.insert(xyuv.end(), p, p + 4);
                }
            }
        }
    }
    const s32 count = static_cast<s32>(xyuv.size() / 4);
    std::vector<u32> colours(count, white);
    if (!v.mRound)
    {
        DrawRect(v.mHole[0], v.mHole[1], v.mHole[2], v.mHole[3], Rgba(0.04f, 0.06f, 0.08f, v.mAlpha));
    }
    DrawPicture(slot, 0, xyuv.data(), colours.data(), count);
}

// A wedge from the map's middle between two angles (clockwise from north), its colour fading out at the rim.
void Wedge(const View& v, f32 a0, f32 a1, u32 inner, u32 outer)
{
    const f32 r = HalfSize(v) * (v.mRound ? 1.0f : 1.5f);
    const f32 xyuv[12] = {v.mCentreX, v.mCentreY, 0, 0, v.mCentreX + r * sinf(a0), v.mCentreY - r * cosf(a0), 0, 0,
                          v.mCentreX + r * sinf(a1), v.mCentreY - r * cosf(a1), 0, 0};
    const u32 colours[3] = {inner, outer, outer};
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 3);
}

void DrawSweep(const View& v, f32 strength)
{
    const s32 kSteps = 28;
    port_AddMinimap(true);
    for (s32 i = 0; i < kSteps; i++)
    {
        const f32 t0 = static_cast<f32>(i) / kSteps, t1 = static_cast<f32>(i + 1) / kSteps;
        const f32 g = 0.32f * strength * (1.0f - t0) * (1.0f - t0) * v.mAlpha;
        Wedge(v, sSweep - kSweepTrail * t1, sSweep - kSweepTrail * t0, Rgba(0.05f * g, 0.5f * g, 0.12f * g, 1), Rgba(0.1f * g, g, 0.25f * g, 1));
    }
    const f32 a = strength * v.mAlpha;
    Wedge(v, sSweep - 0.025f, sSweep + 0.01f, Rgba(0.05f * a, 0.25f * a, 0.08f * a, 1), Rgba(0.25f * a, 0.8f * a, 0.35f * a, 1));
    port_AddMinimap(false);
}

// Dark lines across the screen, every other screen pixel or so.
void DrawScanlines(const View& v, f32 strength)
{
    const f32 step = fmaxf(2.0f, floorf(v.mUi * 1.5f + 0.5f));
    const f32 half = HalfSize(v);
    for (f32 y = floorf(v.mHole[1]); y < v.mHole[3]; y += step)
    {
        // On a round screen, the line's chord of the disc.
        const f32 dy = y + step * 0.25f - v.mCentreY;
        const f32 w = v.mRound ? sqrtf(fmaxf(half * half - dy * dy, 0.0f)) : half;
        DrawRect(v.mCentreX - w, y, v.mCentreX + w, y + step * 0.5f, Rgba(0, 0.02f, 0, strength * v.mAlpha));
    }
}
} // namespace

void ReadyScreen()
{
    static u32 sBuiltFrom; // the map's version the screen was built from, plus one
    const u32 version = sPictures[kMapSlot][0].mVersion + 1;
    ReadyArt();
    if (PortSettings::MinimapScreen() && sBuiltFrom != version && !sPictures[kMapSlot][0].mPixels.empty())
    {
        sBuiltFrom = version;
        BuildScreen();
    }
}

f32 ScreenLens()
{
    return PortSettings::MinimapScreen() ? kScreenLens : 0.0f;
}

void Lens(const View& v, f32* pDx, f32* pDy)
{
    if (v.mLens <= 0.0f)
    {
        return;
    }
    const f32 r = sqrtf(*pDx * *pDx + *pDy * *pDy) / HalfSize(v);
    const f32 f = (1.0f + v.mLens) / (1.0f + v.mLens * r);
    *pDx *= f;
    *pDy *= f;
}

void StepScreen()
{
    static Uint64 sLast;
    const Uint64 now = SDL_GetTicks();
    const f32 dt = sLast ? fminf((now - sLast) / 1000.0f, 0.1f) : 0.0f;
    sLast = now;
    sSweep = remainderf(sSweep + dt * 2 * kPi / kSweepSeconds, 2 * kPi);
}

void DrawScreenMap(const View& v)
{
    if (!PortSettings::MinimapScreen())
    {
        DrawMap(v, false);
        return;
    }
    ReadyScreen();
    DrawLensMap(v, kScreenSlot);
    DrawSweep(v, kSweepStrength);
}

void DrawScreenOver(const View& v)
{
    if (!PortSettings::MinimapScreen())
    {
        return;
    }
    DrawScanlines(v, 0.16f);
    const f32 xyuv[24] = {v.mHole[0], v.mHole[1], 0, 0, v.mHole[2], v.mHole[1], 1, 0, v.mHole[2], v.mHole[3], 1, 1,
                          v.mHole[0], v.mHole[1], 0, 0, v.mHole[2], v.mHole[3], 1, 1, v.mHole[0], v.mHole[3], 0, 1};
    const u32 c = Rgba(1, 1, 1, v.mAlpha);
    const u32 colours[6] = {c, c, c, c, c, c};
    DrawPicture(v.mRound ? kGlassRoundSlot : kGlassSlot, v.mScale, xyuv, colours, 6);
}

f32 SweepLight(const View& v, f32 x, f32 y)
{
    if (!PortSettings::MinimapScreen())
    {
        return 1.0f;
    }
    const f32 angle = atan2f(x - v.mCentreX, v.mCentreY - y);
    f32 since = remainderf(sSweep - angle, 2 * kPi);
    since = since < 0 ? since + 2 * kPi : since;
    return 0.75f + 0.25f * expf(-since * 1.4f);
}

void DrawBead(const View& v, f32 x, f32 y, f32 size, const f32* pRgb, f32 alpha)
{
    ReadyArt();
    const f32 k = floorf(size + 0.5f) / 8.0f;
    DrawIcon(v, kBeadRimSlot, x, y, Rgba(1, 1, 1, alpha), k);
    DrawIcon(v, kBeadSlot, x, y, Rgba(pRgb[0], pRgb[1], pRgb[2], alpha), k);
    DrawIcon(v, kBeadShineSlot, x, y, Rgba(1, 1, 1, alpha), k);
}

void DrawGlow(const View& v, f32 x, f32 y, f32 size, f32 r, f32 g, f32 b)
{
    ReadyArt();
    port_AddMinimap(true);
    DrawIcon(v, kHaloSlot, x, y, Rgba(r, g, b, 1.0f), size / 16.0f * (v.mScale + 1));
    port_AddMinimap(false);
}
} // namespace PortMinimap
#endif
