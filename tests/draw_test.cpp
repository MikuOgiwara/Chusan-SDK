// Draws with chusan/draw.h on a real Direct3D 9 device (hidden window), saves
// the picture, and checks that the device is left as it was:
//   draw_test.exe out.bmp

#include <chusan/draw.h>

#include <cstdio>
#include <fstream>

#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "user32.lib")

static int g_failed = 0;
static void Check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failed;
}

int main(int argc, char** argv) {
    const HWND window = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 640, 360, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferWidth = 640;
    pp.BackBufferHeight = 360;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    IDirect3DDevice9* device = nullptr;
    if (!d3d || FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                                         D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &device))) {
        std::printf("no Direct3D 9 device here\n");
        return 2;
    }

    // State a game could leave behind: another target, a small viewport, a
    // scissor, colour writes off.
    IDirect3DSurface9 *back = nullptr, *other = nullptr, *now = nullptr, *depth = nullptr, *depth_now = nullptr;
    device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(40, 60, 90), 1, 0);
    device->CreateRenderTarget(128, 128, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &other, nullptr);
    device->GetDepthStencilSurface(&depth);
    device->SetRenderTarget(0, other);
    const D3DVIEWPORT9 game_viewport = {5, 6, 70, 80, 0.25f, 0.75f};
    device->SetViewport(&game_viewport);
    const RECT scissor = {1, 2, 3, 4};
    device->SetScissorRect(&scissor);
    device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    device->SetFVF(D3DFVF_XYZ);

    using namespace chusan;
    int width = 0;
    {
        draw::Canvas c(device);
        Check(c.ok() && c.width() == 640 && c.height() == 360, "canvas: size of the picture");
        c.rect(20, 20, 400, 200, draw::rgb(0, 0, 0, 160));
        c.rect(0, 0, 4, 4, draw::rgb(255, 0, 0));
        c.text(32, 24, 32, draw::rgb(255, 255, 255), "Score %d", 1010000);
        c.text(32, 70, 24, draw::rgb(255, 210, 60), "JUSTICE CRITICAL");
        width = c.text(32, 110, 24, draw::rgb(120, 220, 255), "\xE5\x8B\x87\xE8\x80\x85 \xC3\xA9\xC3\xA0 %s", "Wgjpq");
        c.text(32, 150, 16, draw::rgb(255, 255, 255), "small text 0123456789");
    }
    Check(width > 50 && width < 400, "text: returns its width");

    D3DVIEWPORT9 viewport{};
    DWORD value = 0, color = 0, fvf = 0;
    device->GetRenderTarget(0, &now);
    device->GetDepthStencilSurface(&depth_now);
    device->GetViewport(&viewport);
    device->GetRenderState(D3DRS_SCISSORTESTENABLE, &value);
    device->GetRenderState(D3DRS_COLORWRITEENABLE, &color);
    device->GetFVF(&fvf);
    Check(now == other && depth_now == depth, "device: render target and depth put back");
    Check(viewport.X == 5 && viewport.Y == 6 && viewport.Width == 70 && viewport.Height == 80, "device: viewport put back");
    Check(value == TRUE && color == 0 && fvf == D3DFVF_XYZ, "device: states put back");

    IDirect3DSurface9* copy = nullptr;
    D3DLOCKED_RECT lock{};
    device->CreateOffscreenPlainSurface(640, 360, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    if (SUCCEEDED(device->GetRenderTargetData(back, copy)) && SUCCEEDED(copy->LockRect(&lock, nullptr, D3DLOCK_READONLY))) {
        const auto pixel = [&](int x, int y) {
            return *reinterpret_cast<const DWORD*>(static_cast<const char*>(lock.pBits) + y * lock.Pitch + x * 4) & 0xFFFFFF;
        };
        Check(pixel(0, 0) == 0xFF0000 && pixel(3, 3) == 0xFF0000, "rect: covers its pixels");
        Check(pixel(4, 4) == 0x283C5A && pixel(419, 219) != 0x283C5A && pixel(420, 220) == 0x283C5A, "rect: nothing more");
        if (argc > 1) {
            BITMAPFILEHEADER file{};
            BITMAPINFOHEADER info{sizeof(info), 640, -360, 1, 32, BI_RGB};
            file.bfType = 0x4D42;
            file.bfOffBits = sizeof(file) + sizeof(info);
            file.bfSize = file.bfOffBits + 640 * 360 * 4;
            std::ofstream out(argv[1], std::ios::binary);
            out.write(reinterpret_cast<const char*>(&file), sizeof(file));
            out.write(reinterpret_cast<const char*>(&info), sizeof(info));
            for (int y = 0; y < 360; ++y) out.write(static_cast<const char*>(lock.pBits) + y * lock.Pitch, 640 * 4);
        }
    } else {
        Check(false, "read the picture back");
    }
    std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed;
}
