// Text and rectangles on top of the game, from on_frame. No font file, no
// texture to manage, nothing to rebuild when the display mode changes.
//
//   void OnFrame(void* device, void*) {
//       chusan::draw::Canvas c(device);
//       if (!c.ok()) return;
//       c.rect(20, 20, 300, 60, chusan::draw::rgb(0, 0, 0, 160));
//       c.text(30, 30, 32, chusan::draw::rgb(255, 255, 255), "Score %d", 1010000);
//   }
//
// Coordinates are pixels of the game's picture, (0, 0) at the top left. Text
// is UTF-8 (chusan_mod.cmake compiles with /utf-8). Use it from on_frame only.
// Full example: examples/03_draw_text.
//
// ponytail: a letter is drawn as small rectangles, without smoothing. Fine for
// a few hundred letters; use Dear ImGui for a real interface.

#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <utility>
#include <vector>

#pragma comment(lib, "gdi32.lib")

namespace chusan::draw {

using Color = D3DCOLOR;

// alpha: 0 = invisible, 255 = solid.
inline Color rgb(int r, int g, int b, int alpha = 255) { return D3DCOLOR_ARGB(alpha, r, g, b); }

struct Glyph {
    struct Run {
        short x, y, length;
    };
    std::vector<Run> runs;  // horizontal lines of pixels
    int advance = 0;        // where the next letter starts
};

// Draws one character with GDI and keeps its pixels (cached).
inline const Glyph& glyph(int size, unsigned codepoint) {
    static std::map<std::pair<int, unsigned>, Glyph> cache;
    const auto key = std::make_pair(size, codepoint);
    const auto found = cache.find(key);
    if (found != cache.end()) return found->second;
    Glyph& g = cache[key];
    if (size < 1 || size > 500) return g;

    wchar_t text[2] = {static_cast<wchar_t>(codepoint), 0};
    int length = 1;
    if (codepoint > 0xFFFF) {
        text[0] = static_cast<wchar_t>(0xD800 + ((codepoint - 0x10000) >> 10));
        text[1] = static_cast<wchar_t>(0xDC00 + ((codepoint - 0x10000) & 0x3FF));
        length = 2;
    }
    const int side = size * 2;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = side;
    info.bmiHeader.biHeight = -side;  // top row first
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    const HFONT font = CreateFontW(-size, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (bitmap && bits && font) {
        const HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
        const HGDIOBJ old_font = SelectObject(dc, font);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        TextOutW(dc, 0, 0, text, length);
        SIZE extent{};
        GetTextExtentPoint32W(dc, text, length, &extent);
        GdiFlush();
        g.advance = extent.cx;
        const std::uint32_t* pixels = static_cast<const std::uint32_t*>(bits);
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                const int start = x;
                while (x < side && (pixels[y * side + x] & 0xFFFFFF)) ++x;
                if (x > start)
                    g.runs.push_back({static_cast<short>(start), static_cast<short>(y), static_cast<short>(x - start)});
            }
        }
        SelectObject(dc, old_font);
        SelectObject(dc, old_bitmap);
    }
    if (font) DeleteObject(font);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    return g;
}

// Next character of a UTF-8 text; invalid bytes come out as U+FFFD.
inline unsigned next_character(const char*& s) {
    const unsigned char c = static_cast<unsigned char>(*s++);
    const int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (more < 0) return 0xFFFD;
    unsigned value = more == 0 ? c : c & (0x3Fu >> more);
    for (int i = 0; i < more; ++i) {
        if ((static_cast<unsigned char>(*s) & 0xC0) != 0x80) return 0xFFFD;
        value = (value << 6) | (static_cast<unsigned char>(*s++) & 0x3F);
    }
    return value;
}

// One frame of drawing. Everything is sent to the screen when the canvas goes
// out of scope; the game's device is then put back as it was.
class Canvas {
public:
    explicit Canvas(void* d3d9_device) : device_(static_cast<IDirect3DDevice9*>(d3d9_device)) {
        D3DSURFACE_DESC desc{};
        if (!device_ || FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &target_)) ||
            FAILED(target_->GetDesc(&desc)))
            return;
        width_ = static_cast<int>(desc.Width);
        height_ = static_cast<int>(desc.Height);
    }
    ~Canvas() {
        if (ok() && !vertices_.empty()) flush();
        if (target_) target_->Release();
    }
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    bool ok() const { return width_ > 0; }
    int width() const { return width_; }
    int height() const { return height_; }

    void rect(int x, int y, int w, int h, Color color) {
        const float left = x - 0.5f, top = y - 0.5f, right = left + w, bottom = top + h;
        const Vertex corners[6] = {{left, top, 0, 1, color},    {right, top, 0, 1, color},
                                   {left, bottom, 0, 1, color}, {right, top, 0, 1, color},
                                   {right, bottom, 0, 1, color}, {left, bottom, 0, 1, color}};
        vertices_.insert(vertices_.end(), corners, corners + 6);
    }

    // printf-style, cut after about 500 bytes. `size` is the height of the
    // letters in pixels. Returns the width of the text.
    int text(int x, int y, int size, Color color, const char* fmt, ...) {
        char buf[512];
        va_list ap;
        va_start(ap, fmt);
        std::vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        int at = x;
        for (const char* s = buf; *s;) {
            const Glyph& g = glyph(size, next_character(s));
            for (const Glyph::Run& run : g.runs) rect(at + run.x, y + run.y, run.length, 1, color);
            at += g.advance;
        }
        return at - x;
    }

private:
    struct Vertex {
        float x, y, z, rhw;
        Color color;
    };

    void flush() {
        IDirect3DStateBlock9* state = nullptr;
        if (FAILED(device_->CreateStateBlock(D3DSBT_ALL, &state))) return;  // remembers the game's state
        IDirect3DSurface9* old_target = nullptr;  // not part of a state block
        IDirect3DSurface9* old_depth = nullptr;
        device_->GetRenderTarget(0, &old_target);
        device_->GetDepthStencilSurface(&old_depth);
        device_->SetRenderTarget(0, target_);
        device_->SetDepthStencilSurface(nullptr);
        const D3DVIEWPORT9 full = {0, 0, static_cast<DWORD>(width_), static_cast<DWORD>(height_), 0.0f, 1.0f};
        device_->SetViewport(&full);

        device_->SetVertexShader(nullptr);
        device_->SetPixelShader(nullptr);
        device_->SetTexture(0, nullptr);
        device_->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        device_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        device_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device_->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        static const struct {
            D3DRENDERSTATETYPE state;
            DWORD value;
        } kStates[] = {
            {D3DRS_ZENABLE, FALSE},          {D3DRS_ZWRITEENABLE, FALSE},
            {D3DRS_STENCILENABLE, FALSE},    {D3DRS_ALPHATESTENABLE, FALSE},
            {D3DRS_SCISSORTESTENABLE, FALSE}, {D3DRS_CLIPPLANEENABLE, 0},
            {D3DRS_LIGHTING, FALSE},         {D3DRS_FOGENABLE, FALSE},
            {D3DRS_CULLMODE, D3DCULL_NONE},  {D3DRS_FILLMODE, D3DFILL_SOLID},
            {D3DRS_SHADEMODE, D3DSHADE_GOURAUD}, {D3DRS_SRGBWRITEENABLE, FALSE},
            {D3DRS_COLORWRITEENABLE, 0xF},   {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
            {D3DRS_ALPHABLENDENABLE, TRUE},  {D3DRS_BLENDOP, D3DBLENDOP_ADD},
            {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
        };
        for (const auto& s : kStates) device_->SetRenderState(s.state, s.value);

        const bool scene = SUCCEEDED(device_->BeginScene());
        constexpr std::size_t kBatch = 3 * 20000;
        for (std::size_t i = 0; i < vertices_.size(); i += kBatch) {
            const std::size_t left = vertices_.size() - i;
            const std::size_t count = left < kBatch ? left : kBatch;
            device_->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(count / 3), &vertices_[i], sizeof(Vertex));
        }
        if (scene) device_->EndScene();

        if (old_target) device_->SetRenderTarget(0, old_target);
        device_->SetDepthStencilSurface(old_depth);
        state->Apply();  // after the render target: changing it resets the viewport
        state->Release();
        if (old_target) old_target->Release();
        if (old_depth) old_depth->Release();
    }

    IDirect3DDevice9* device_;
    IDirect3DSurface9* target_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    std::vector<Vertex> vertices_;
};

} // namespace chusan::draw
