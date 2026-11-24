#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <roapi.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <vantage/abi/key.h>

#include <cmath>
#include <cstring>
#if defined(NTDDI_WIN11_GE) && __has_include(<winrt/Windows.UI.Input.h>) && __has_include(<winrt/Windows.UI.Core.h>)
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Core.h>
#define VANTAGE_WINRT_TOUCHPAD 1
#endif

extern "C" void sim_post_workspace(uint32_t command);

namespace {
using RegisterTouchpad = BOOL (WINAPI*)(HWND, BOOL);
using ReadTouchpad = BOOL (WINAPI*)(UINT32, UINT32*, POINTER_TOUCH_INFO*);
ReadTouchpad read_touchpad;

template<typename Function> Function user32_function(const char* name, WORD ordinal = 0) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    FARPROC address = GetProcAddress(user32, name);
    if (!address && ordinal) address = GetProcAddress(user32, MAKEINTRESOURCEA(ordinal));
    Function result;
    static_assert(sizeof(result) == sizeof(address));
    std::memcpy(&result, &address, sizeof(result));
    return result;
}

struct TwoFingerGesture {
    UINT32 first, second;
    double distance, center_x, center_y;
    bool delivered;
} gesture;

void process_touchpad(UINT32 pointer) {
    POINTER_TOUCH_INFO frame[8]{};
    UINT32 size = ARRAYSIZE(frame);
    if (!read_touchpad(pointer, &size, frame)) { gesture = {}; return; }
    const POINTER_INFO* contacts[2]{};
    unsigned count = 0;
    for (UINT32 i = 0; i < size; ++i) {
        const auto& info = frame[i].pointerInfo;
        if (!(info.pointerFlags & POINTER_FLAG_INCONTACT)) continue;
        if (count == 2) { gesture = {}; return; }
        contacts[count++] = &info;
    }
    if (count != 2) { gesture = {}; return; }
    if (contacts[0]->pointerId > contacts[1]->pointerId) {
        const auto* first = contacts[0];
        contacts[0] = contacts[1];
        contacts[1] = first;
    }
    POINT a = contacts[0]->ptHimetricLocation, b = contacts[1]->ptHimetricLocation;
    double distance = std::hypot((double)a.x - b.x, (double)a.y - b.y);
    double x = ((double)a.x + b.x) / 2, y = ((double)a.y + b.y) / 2;
    if (gesture.first != contacts[0]->pointerId || gesture.second != contacts[1]->pointerId) {
        gesture = {contacts[0]->pointerId, contacts[1]->pointerId, distance, x, y, false};
        return;
    }
    if (gesture.delivered || gesture.distance < 500) return;
    double dx = x - gesture.center_x, dy = y - gesture.center_y;
    if (distance < gesture.distance * 0.84 && std::hypot(dx, dy) < gesture.distance * 0.22) {
        sim_post_workspace(KEY_WORKSPACE_SHOW);
    } else if (std::abs(distance - gesture.distance) < gesture.distance * 0.10 &&
               (std::abs(dx) >= 700 || std::abs(dy) >= 700)) {
        double direction = std::abs(dx) > std::abs(dy) ? dx : dy;
        sim_post_workspace(direction < 0 ? KEY_WORKSPACE_SCROLL_NEXT : KEY_WORKSPACE_SCROLL_PREVIOUS);
    } else return;
    gesture.delivered = true;
}

#ifdef VANTAGE_WINRT_TOUCHPAD
namespace input = winrt::Windows::UI::Input;
namespace core = winrt::Windows::UI::Core;
input::TouchpadGesturesController controller{nullptr};
input::PhysicalGestureRecognizer swipe{nullptr};
bool apartment;

void install_swipes() {
    HRESULT initialized = RoInitialize(RO_INIT_SINGLETHREADED);
    apartment = SUCCEEDED(initialized);
    try {
        if (!input::TouchpadGesturesController::IsSupported()) return;
        swipe = input::PhysicalGestureRecognizer();
        swipe.GestureSettings(input::GestureSettings::ManipulationTranslateX |
                              input::GestureSettings::ManipulationTranslateY);
        swipe.ManipulationCompleted([](const auto&, const input::ManipulationCompletedEventArgs& event) {
            auto p = event.Cumulative().Translation;
            if (std::abs(p.X) >= 24 && std::abs(p.X) > std::abs(p.Y) * 1.5f)
                sim_post_workspace(p.X < 0 ? KEY_WORKSPACE_NEXT : KEY_WORKSPACE_PREVIOUS);
        });
        controller = input::TouchpadGesturesController::CreateForProcess();
        controller.SupportedGestures(input::TouchpadGlobalGestureKinds::ThreeFingerManipulations);
        controller.PointerPressed([](const auto&, const core::PointerEventArgs& event) {
            if (swipe) swipe.ProcessDownEvent(event.CurrentPoint());
        });
        controller.PointerMoved([](const auto&, const core::PointerEventArgs& event) {
            if (swipe) swipe.ProcessMoveEvents(event.GetIntermediatePoints());
        });
        controller.PointerReleased([](const auto&, const core::PointerEventArgs& event) {
            if (swipe) swipe.ProcessUpEvent(event.CurrentPoint());
        });
        controller.Enabled(true);
    } catch (const winrt::hresult_error&) {
        controller = nullptr;
        swipe = nullptr;
    }
}

void remove_swipes() {
    controller = nullptr;
    swipe = nullptr;
    if (apartment) RoUninitialize();
    apartment = false;
}
#endif

LRESULT CALLBACK touchpad_window(HWND window, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR tag, DWORD_PTR) {
    if (message == WM_MOUSEWHEEL && (GET_KEYSTATE_WPARAM(wparam) & MK_CONTROL)) {
        if (GET_WHEEL_DELTA_WPARAM(wparam) < 0) sim_post_workspace(KEY_WORKSPACE_SHOW);
        return 0;
    }
    if (read_touchpad && (message == WM_POINTERDOWN || message == WM_POINTERUPDATE || message == WM_POINTERUP)) {
        UINT32 pointer = GET_POINTERID_WPARAM(wparam);
        POINTER_INPUT_TYPE type;
        if (GetPointerType(pointer, &type) && type == PT_TOUCHPAD) {
            process_touchpad(pointer);
            return 0;
        }
    }
    if (message == WM_KILLFOCUS) gesture = {};
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, touchpad_window, tag);
        read_touchpad = nullptr;
        gesture = {};
#ifdef VANTAGE_WINRT_TOUCHPAD
        remove_swipes();
#endif
    }
    return DefSubclassProc(window, message, wparam, lparam);
}
}

extern "C" void sim_install_touchpad(SDL_Window* window) {
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WINDOWS) return;
    HWND native = info.info.win.window;
    if (!SetWindowSubclass(native, touchpad_window, 1, 0)) return;
    auto enable = user32_function<RegisterTouchpad>("RegisterTouchpadCapableWindow");
    auto read = user32_function<ReadTouchpad>("GetPointerFrameTouchpadInfo", 2693);
    if (enable && read && enable(native, TRUE)) read_touchpad = read;
#ifdef VANTAGE_WINRT_TOUCHPAD
    install_swipes();
#endif
}
