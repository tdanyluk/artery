#pragma once

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The only window: the app's icon and name, what happens right now, and how far it is. The work runs in a thread of
// its own, so this always moves smoothly.
class Window {
public:
    struct Button {
        std::wstring text;
        std::function<void()> clicked;
    };

    explicit Window(const std::wstring &title);
    ~Window();

    // From any thread
    void say(const std::wstring &text, std::vector<Button> buttons = {});
    void setProgress(double share); // 0 to 1; below 0: no bar
    void closeSoon();               // fades out

    void work(std::function<void()> job); // in the background; the window can't be closed meanwhile
    void show();                          // until it's closed

private:
    static LRESULT CALLBACK onMessage(HWND window, UINT message, WPARAM wide, LPARAM value);
    LRESULT handle(UINT message, WPARAM wide, LPARAM value);
    void createTarget();
    void draw();
    void drawBar(double seconds);
    void drawButtons();
    void drawText(const std::wstring &text, IDWriteTextFormat *format, D2D1_RECT_F place, UINT32 colour, float opacity = 1);
    void fill(D2D1_RECT_F place, float radius, UINT32 colour, float opacity = 1);
    D2D1_RECT_F placeOf(size_t button, size_t count) const;
    int buttonAt(LPARAM position);
    void click(int button);
    Microsoft::WRL::ComPtr<IDWriteTextFormat> font(float size, DWRITE_FONT_WEIGHT weight);
    float scale() const { return float(GetDpiForWindow(window_)) / 96.f; }

    HWND window_ = nullptr;
    std::wstring title_;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> gleam_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> icon_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> big_, normal_, strong_;

    std::mutex mutex_; // guards the next ones
    std::wstring text_;
    std::vector<Button> buttons_;
    double wanted_ = -1;
    bool leaving_ = false;
    std::atomic<bool> busy_ = false;

    double shown_ = 0, fade_ = 0; // the bar follows its value, the window appears and goes
    int hot_ = -1;                // the button under the mouse
    LARGE_INTEGER last_{};
    double seconds_ = 0;
    std::jthread worker_;
};
