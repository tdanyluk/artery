#include "window.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

namespace {

// In points: the window is as big as the screen's scale asks for
constexpr float kWidth = 460, kHeight = 250, kMargin = 32, kIcon = 72, kButtonWidth = 112, kButtonHeight = 36,
                kGleam = 110;
constexpr UINT32 kBackground = 0x151619, kTrack = 0x262a33, kTeal = 0x29d0c6, kButton = 0x0f8a85, kLight = 0xc8fff8, kText = 0xe8eaf0, kDim = 0x9aa1b0,
                 kPlain = 0x2b303b;
constexpr double kFadeSeconds = 0.18, kFollowSeconds = 0.12, kGleamSeconds = 1.6;

D2D1_COLOR_F colourOf(UINT32 rgb, float opacity) { return D2D1::ColorF(rgb, opacity); }

} // namespace

Window::Window(const std::wstring &title) : title_(title)
{
    const HINSTANCE self = GetModuleHandleW(nullptr);
    const WNDCLASSEXW type{.cbSize = sizeof type, .lpfnWndProc = onMessage, .hInstance = self, .hIcon = LoadIconW(self, MAKEINTRESOURCEW(1)),
                           .hCursor = LoadCursorW(nullptr, IDC_ARROW), .lpszClassName = L"ArterySetup"};
    RegisterClassExW(&type);
    const float factor = float(GetDpiForSystem()) / 96.f;
    const int width = int(kWidth * factor), height = int(kHeight * factor);
    window_ = CreateWindowExW(WS_EX_LAYERED, type.lpszClassName, title.c_str(), WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                              (GetSystemMetrics(SM_CXSCREEN) - width) / 2, (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height,
                              nullptr, nullptr, self, this);
    SetLayeredWindowAttributes(window_, 0, 0, LWA_ALPHA);
    const DWM_WINDOW_CORNER_PREFERENCE round = DWMWCP_ROUND; // Windows 10 ignores it
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &round, sizeof round);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(write_.GetAddressOf()));
    big_ = font(28, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    normal_ = font(14, DWRITE_FONT_WEIGHT_NORMAL);
    normal_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    strong_ = font(14, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    strong_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    strong_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

Window::~Window()
{
    if (window_)
        DestroyWindow(window_);
}

Microsoft::WRL::ComPtr<IDWriteTextFormat> Window::font(float size, DWRITE_FONT_WEIGHT weight)
{
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    write_->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en",
                             format.GetAddressOf());
    return format;
}

void Window::say(const std::wstring &text, std::vector<Button> buttons)
{
    const std::lock_guard lock(mutex_);
    text_ = text;
    buttons_ = std::move(buttons);
    hot_ = -1;
}

void Window::setProgress(double share)
{
    const std::lock_guard lock(mutex_);
    wanted_ = share;
}

void Window::closeSoon()
{
    const std::lock_guard lock(mutex_);
    leaving_ = true;
}

void Window::work(std::function<void()> job)
{
    if (worker_.joinable())
        worker_.join();
    busy_ = true;
    worker_ = std::jthread([this, job = std::move(job)] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        job();
        CoUninitialize();
        busy_ = false;
    });
}

void Window::show()
{
    ShowWindow(window_, SW_SHOWNORMAL);
    SetForegroundWindow(window_);
    QueryPerformanceCounter(&last_);
    for (MSG message{};;) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT)
                return;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        draw(); // waits for the screen's next picture
    }
}

LRESULT CALLBACK Window::onMessage(HWND window, UINT message, WPARAM wide, LPARAM value)
{
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(value)->lpCreateParams));
    auto *self = reinterpret_cast<Window *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self || message == WM_NCCREATE)
        return DefWindowProcW(window, message, wide, value);
    self->window_ = window;
    return self->handle(message, wide, value);
}

LRESULT Window::handle(UINT message, WPARAM wide, LPARAM value)
{
    switch (message) {
    case WM_DPICHANGED: {
        const RECT &place = *reinterpret_cast<const RECT *>(value);
        SetWindowPos(window_, nullptr, place.left, place.top, place.right - place.left, place.bottom - place.top, SWP_NOZORDER | SWP_NOACTIVATE);
        target_ = nullptr;
        return 0;
    }
    case WM_NCHITTEST: { // it can be moved by its background
        POINT point{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        ScreenToClient(window_, &point);
        return buttonAt(MAKELPARAM(point.x, point.y)) < 0 ? HTCAPTION : HTCLIENT;
    }
    case WM_NCMOUSEMOVE:
        hot_ = -1;
        break;
    case WM_MOUSEMOVE:
        hot_ = buttonAt(value);
        return 0;
    case WM_LBUTTONUP:
        click(buttonAt(value));
        return 0;
    case WM_KEYDOWN:
        if (wide == VK_RETURN)
            click(0);
        else if (wide == VK_ESCAPE)
            SendMessageW(window_, WM_CLOSE, 0, 0);
        return 0;
    case WM_CLOSE:
        if (!busy_)
            closeSoon();
        return 0;
    case WM_PAINT:
        ValidateRect(window_, nullptr); // show() draws all the time
        return 0;
    }
    return DefWindowProcW(window_, message, wide, value);
}

D2D1_RECT_F Window::placeOf(size_t button, size_t count) const
{
    const float right = kWidth - kMargin - float(count - 1 - button) * (kButtonWidth + 10);
    return D2D1::RectF(right - kButtonWidth, kHeight - 24 - kButtonHeight, right, kHeight - 24);
}

int Window::buttonAt(LPARAM position)
{
    const std::lock_guard lock(mutex_);
    const float x = float(GET_X_LPARAM(position)) / scale(), y = float(GET_Y_LPARAM(position)) / scale();
    for (size_t i = 0; i < buttons_.size(); ++i)
        if (const auto place = placeOf(i, buttons_.size()); x >= place.left && x < place.right && y >= place.top && y < place.bottom)
            return int(i);
    return -1;
}

void Window::click(int button)
{
    std::function<void()> clicked;
    {
        const std::lock_guard lock(mutex_);
        if (button >= 0 && button < int(buttons_.size()))
            clicked = buttons_[button].clicked;
    }
    if (clicked)
        clicked();
}

void Window::createTarget()
{
    RECT size;
    GetClientRect(window_, &size);
    const float dpi = float(GetDpiForWindow(window_));
    factory_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi, dpi),
                                     D2D1::HwndRenderTargetProperties(window_, D2D1::SizeU(size.right, size.bottom)),
                                     target_.ReleaseAndGetAddressOf());
    if (!target_)
        return;
    target_->CreateSolidColorBrush(D2D1::ColorF(0), brush_.ReleaseAndGetAddressOf());
    const D2D1_GRADIENT_STOP light[] = {{0, colourOf(kLight, 0)}, {0.5f, colourOf(kLight, 0.8f)}, {1, colourOf(kLight, 0)}};
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> stops;
    target_->CreateGradientStopCollection(light, 3, stops.GetAddressOf());
    target_->CreateLinearGradientBrush({}, stops.Get(), gleam_.ReleaseAndGetAddressOf());
    const int pixels = int(kIcon * scale());
    const auto icon = HICON(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, pixels, pixels, 0));
    std::vector<UINT32> data(size_t(pixels) * pixels);
    const BITMAPINFO info{.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = pixels, .biHeight = -pixels, .biPlanes = 1, .biBitCount = 32}};
    ICONINFO parts{};
    const HDC screen = GetDC(nullptr);
    if (GetIconInfo(icon, &parts))
        GetDIBits(screen, parts.hbmColor, 0, pixels, data.data(), const_cast<BITMAPINFO *>(&info), DIB_RGB_COLORS);
    ReleaseDC(nullptr, screen);
    DeleteObject(parts.hbmColor);
    DeleteObject(parts.hbmMask);
    DestroyIcon(icon);
    for (UINT32 &p : data) { // Direct2D wants the colours multiplied with their opacity
        const UINT32 a = p >> 24, r = (p >> 16 & 255) * a / 255, g = (p >> 8 & 255) * a / 255, b = (p & 255) * a / 255;
        p = a << 24 | r << 16 | g << 8 | b;
    }
    target_->CreateBitmap(D2D1::SizeU(pixels, pixels), data.data(), pixels * 4,
                          D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi),
                          icon_.ReleaseAndGetAddressOf());
}

void Window::fill(D2D1_RECT_F place, float radius, UINT32 colour, float opacity)
{
    brush_->SetColor(colourOf(colour, opacity));
    target_->FillRoundedRectangle(D2D1::RoundedRect(place, radius, radius), brush_.Get());
}

void Window::drawText(const std::wstring &text, IDWriteTextFormat *format, D2D1_RECT_F place, UINT32 colour, float opacity)
{
    brush_->SetColor(colourOf(colour, opacity));
    target_->DrawTextW(text.c_str(), UINT32(text.size()), format, place, brush_.Get());
}

void Window::drawBar(double seconds)
{
    if (wanted_ < 0)
        return;
    shown_ += (std::min(wanted_, 1.0) - shown_) * (1 - std::exp(-seconds / kFollowSeconds));
    const D2D1_RECT_F track = D2D1::RectF(kMargin, 178, kWidth - kMargin, 186);
    fill(track, 4, kTrack);
    const float length = std::max(8.f, float(shown_) * (track.right - track.left));
    const D2D1_RECT_F done = D2D1::RectF(track.left, track.top, track.left + length, track.bottom);
    fill(done, 4, kTeal);
    // A light that runs along the bar shows that it's still at work
    const float start = done.left + float(std::fmod(seconds_, kGleamSeconds) / kGleamSeconds) * (length + kGleam) - kGleam;
    gleam_->SetStartPoint({start, 0});
    gleam_->SetEndPoint({start + kGleam, 0});
    target_->FillRoundedRectangle(D2D1::RoundedRect(done, 4, 4), gleam_.Get());
}

void Window::drawButtons()
{
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const D2D1_RECT_F place = placeOf(i, buttons_.size());
        fill(place, 9, i == 0 ? kButton : kPlain, hot_ == int(i) ? 0.85f : 1.f);
        drawText(buttons_[i].text, strong_.Get(), place, 0xffffff);
    }
}

void Window::draw()
{
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const double seconds = double(now.QuadPart - last_.QuadPart) / double(frequency.QuadPart);
    last_ = now;
    seconds_ += seconds;
    if (!target_)
        createTarget();
    if (!target_)
        return Sleep(15);
    {
        const std::lock_guard lock(mutex_);
        fade_ = std::clamp(fade_ + (leaving_ ? -seconds : seconds) / kFadeSeconds, 0.0, 1.0);
        if (leaving_ && fade_ == 0)
            PostQuitMessage(0);
        target_->BeginDraw();
        target_->Clear(D2D1::ColorF(kBackground));
        if (icon_)
            target_->DrawBitmap(icon_.Get(), D2D1::RectF(kMargin, 36, kMargin + kIcon, 36 + kIcon));
        const float left = kMargin + kIcon + 20, right = kWidth - kMargin;
        drawText(title_, big_.Get(), D2D1::RectF(left, 40, right, 80), kText);
        const bool bar = wanted_ >= 0;
        drawText(bar ? L"Version " SETUP_VERSION : text_, normal_.Get(), D2D1::RectF(left, 80, right, 180), kDim);
        if (bar)
            drawText(text_, normal_.Get(), D2D1::RectF(kMargin, 148, right, 176), kText);
        drawBar(seconds);
        drawButtons();
    }
    if (target_->EndDraw() == D2DERR_RECREATE_TARGET)
        target_ = nullptr;
    SetLayeredWindowAttributes(window_, 0, BYTE(std::lround(fade_ * 255)), LWA_ALPHA);
}
