#include <windows.h>
#include <gdiplus.h>
#include <string>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")

using namespace Gdiplus;

int wmain(int argc, wchar_t** argv) {
    if (argc < 7) {
        wprintf(L"usage: capture x y w h out.png\n");
        return 1;
    }
    const int x = _wtoi(argv[1]);
    const int y = _wtoi(argv[2]);
    const int w = _wtoi(argv[3]);
    const int h = _wtoi(argv[4]);
    const wchar_t* out = argv[5];
    const int delayMs = argc > 6 ? _wtoi(argv[6]) : 0;
    if (delayMs > 0) Sleep(delayMs);

    GdiplusStartupInput input;
    ULONG_PTR token = 0;
    if (GdiplusStartup(&token, &input, nullptr) != Ok) return 2;

    int result = 0;
    {
        Bitmap bitmap(w, h, PixelFormat32bppARGB);
        Graphics graphics(&bitmap);
        HDC targetDc = graphics.GetHDC();
        HDC screen = GetDC(nullptr);
        if (!BitBlt(targetDc, 0, 0, w, h, screen, x, y, SRCCOPY | CAPTUREBLT)) result = 3;
        ReleaseDC(nullptr, screen);
        graphics.ReleaseHDC(targetDc);

        CLSID pngEncoder{};
        CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &pngEncoder);
        if (bitmap.Save(out, &pngEncoder, nullptr) != Ok) result = 4;
    }
    GdiplusShutdown(token);
    return result;
}
