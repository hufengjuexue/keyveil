#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shlobj.h>
#include <string>
#include <functional>
#include <atomic>
#include "../third_party/WebView2.h"

namespace keyveil {

// Direct Evergreen EmbeddedBrowserWebView.dll export — zero external WebView2Loader.dll needed!
using PFN_CreateWebViewEnvironmentWithOptionsInternal = HRESULT (STDAPICALLTYPE*)(
    bool checkRunningInstance,
    int runtimeType,
    PCWSTR userDataFolder,
    IUnknown* environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler);

inline std::wstring FindEmbeddedWebViewDll() {
    struct RegLoc { HKEY root; const wchar_t* path; };
    const RegLoc locs[] = {
        { HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" },
        { HKEY_CURRENT_USER,  L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" },
        { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" },
    };

    for (const auto& r : locs) {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(r.root, r.path, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            wchar_t pv[128] = {}, loc[MAX_PATH] = {};
            DWORD pvSz = sizeof(pv), locSz = sizeof(loc);
            bool hasPv = (RegQueryValueExW(hKey, L"pv", nullptr, nullptr, (LPBYTE)pv, &pvSz) == ERROR_SUCCESS && pv[0] != 0);
            bool hasLoc = (RegQueryValueExW(hKey, L"location", nullptr, nullptr, (LPBYTE)loc, &locSz) == ERROR_SUCCESS && loc[0] != 0);
            RegCloseKey(hKey);

            std::wstring base = hasLoc ? std::wstring(loc) : L"C:\\Program Files (x86)\\Microsoft\\EdgeWebView\\Application";
            if (hasPv) {
                std::wstring dll = base + L"\\" + pv + L"\\EBWebView\\x64\\EmbeddedBrowserWebView.dll";
                if (GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES) return dll;
            }
            // Fallback: scan version subfolders
            WIN32_FIND_DATAW fd{};
            HANDLE hFind = FindFirstFileW((base + L"\\*").c_str(), &fd);
            if (hFind != INVALID_HANDLE_VALUE) {
                do {
                    if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] >= L'0' && fd.cFileName[0] <= L'9') {
                        std::wstring dll = base + L"\\" + fd.cFileName + L"\\EBWebView\\x64\\EmbeddedBrowserWebView.dll";
                        if (GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES) {
                            FindClose(hFind);
                            return dll;
                        }
                    }
                } while (FindNextFileW(hFind, &fd));
                FindClose(hFind);
            }
        }
    }
    return L"";
}

inline std::wstring GetWebViewUserDataDir() {
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf))) {
        std::wstring dir = std::wstring(buf) + L"\\Keyveil";
        CreateDirectoryW(dir.c_str(), nullptr);
        dir += L"\\WebView2";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    return L"";
}

inline void ApplyWin11FluentBackdrop(HWND hwnd) {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

    DWORD corner = 2 /* DWMWCP_ROUND */;
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));

    // Win11 22H2+ native Acrylic backdrop (3 = DWMSBT_TRANSIENTWINDOW / Acrylic)
    DWORD backdrop = 3;
    DwmSetWindowAttribute(hwnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &backdrop, sizeof(backdrop));

    MARGINS margins = { -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);
}

// Lightweight COM Callback helper
template <typename Interface, typename Fn>
class ComCallback : public Interface {
    std::atomic<ULONG> ref_{1};
    Fn fn_;
public:
    explicit ComCallback(Fn fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == __uuidof(Interface)) {
            *ppv = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }
    template <typename... Args>
    HRESULT invoke(Args... args) { return fn_(args...); }
};

class EnvCompletedHandler : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    std::atomic<ULONG> ref_{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn_;
public:
    explicit EnvCompletedHandler(std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler) {
            *ppv = this; AddRef(); return S_OK;
        }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Environment* env) override { return fn_(res, env); }
};

class CtrlCompletedHandler : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    std::atomic<ULONG> ref_{1};
    std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn_;
public:
    explicit CtrlCompletedHandler(std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler) {
            *ppv = this; AddRef(); return S_OK;
        }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Controller* ctrl) override { return fn_(res, ctrl); }
};

class MsgReceivedHandler : public ICoreWebView2WebMessageReceivedEventHandler {
    std::atomic<ULONG> ref_{1};
    std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> fn_;
public:
    explicit MsgReceivedHandler(std::function<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2WebMessageReceivedEventHandler) {
            *ppv = this; AddRef(); return S_OK;
        }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) override {
        return fn_(sender, args);
    }
};

class WebViewHost {
public:
    HWND hwnd = nullptr;
    std::function<void(const std::string&)> onMessage;
    std::function<void()> onReady;
    std::function<void()> onClosed;

    bool IsOpen() const { return hwnd != nullptr && IsWindow(hwnd); }

    bool Open(HINSTANCE hInst, const std::wstring& htmlContent, int width = 1180, int height = 656) {
        if (IsOpen()) {
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
            return true;
        }
        html_ = htmlContent;
        shown_ = false;
        generation_++;
        int myGen = generation_;

        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc{ sizeof(wc) };
            wc.lpfnWndProc = StaticWndProc;
            wc.hInstance = hInst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
            wc.hIconSm = wc.hIcon;
            wc.lpszClassName = L"KeyveilMainPanelClass";
            wc.hbrBackground = CreateSolidBrush(RGB(24, 24, 27));
            RegisterClassExW(&wc);
            reg = true;
        }

        RECT wa{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        HDC hdc = GetDC(nullptr);
        int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
        if (hdc) ReleaseDC(nullptr, hdc);
        int sw = MulDiv(width, dpi, 96);
        int sh = MulDiv(height, dpi, 96);
        int maxW = (wa.right - wa.left) - 40;
        int maxH = (wa.bottom - wa.top) - 40;
        if (sw > maxW) sw = maxW;
        if (sh > maxH) sh = maxH;
        int x = wa.left + ((wa.right - wa.left) - sw) / 2;
        int y = wa.top + ((wa.bottom - wa.top) - sh) / 2;

        // Create hidden first so WebView2 paints dark frame BEFORE first reveal (0ms white flash!)
        hwnd = CreateWindowExW(
            WS_EX_APPWINDOW,
            L"KeyveilMainPanelClass",
            L"Keyveil",
            WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_SYSMENU,
            x, y, sw, sh,
            nullptr, nullptr, hInst, this);
        if (!hwnd) return false;

        ApplyWin11FluentBackdrop(hwnd);
        // Fallback timer (1200ms) in case WebView2 takes unusually long or fails
        SetTimer(hwnd, 9001, 1200, nullptr);

        // Load EmbeddedBrowserWebView.dll dynamically (zero external WebView2Loader.dll)
        if (!hDll_) {
            std::wstring dllPath = FindEmbeddedWebViewDll();
            if (!dllPath.empty()) {
                hDll_ = LoadLibraryExW(dllPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
                if (!hDll_) hDll_ = LoadLibraryW(dllPath.c_str());
            }
        }
        if (!hDll_) return false;

        auto fnCreate = reinterpret_cast<PFN_CreateWebViewEnvironmentWithOptionsInternal>(
            GetProcAddress(hDll_, "CreateWebViewEnvironmentWithOptionsInternal"));
        if (!fnCreate) return false;

        std::wstring userData = GetWebViewUserDataDir();
        auto* envHandler = new EnvCompletedHandler([this, myGen](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(hr) || !env || myGen != generation_ || !IsOpen()) return S_OK;
            env_ = env;
            env_->AddRef();
            auto* ctrlHandler = new CtrlCompletedHandler([this, myGen](HRESULT hr2, ICoreWebView2Controller* ctrl) -> HRESULT {
                if (FAILED(hr2) || !ctrl || myGen != generation_ || !IsOpen()) {
                    if (ctrl) ctrl->Close();
                    return S_OK;
                }
                ctrl_ = ctrl;
                ctrl_->AddRef();

                // Transparent background so native Win11 DWM Acrylic shines directly through!
                ICoreWebView2Controller2* ctrl2 = nullptr;
                if (SUCCEEDED(ctrl_->QueryInterface(IID_ICoreWebView2Controller2, (void**)&ctrl2)) && ctrl2) {
                    COREWEBVIEW2_COLOR transparent = { 0, 0, 0, 0 };
                    ctrl2->put_DefaultBackgroundColor(transparent);
                    ctrl2->Release();
                }

                ctrl_->get_CoreWebView2(&webview_);
                if (webview_) {
                    ICoreWebView2Settings* settings = nullptr;
                    if (SUCCEEDED(webview_->get_Settings(&settings)) && settings) {
                        settings->put_AreDefaultContextMenusEnabled(FALSE);
                        settings->put_AreDevToolsEnabled(FALSE);
                        settings->put_IsStatusBarEnabled(FALSE);
                        settings->put_IsZoomControlEnabled(FALSE);
                        settings->Release();
                    }
                    auto* msgHandler = new MsgReceivedHandler([this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                        LPWSTR raw = nullptr;
                        if (SUCCEEDED(args->get_WebMessageAsJson(&raw)) && raw) {
                            int n = WideCharToMultiByte(CP_UTF8, 0, raw, -1, nullptr, 0, nullptr, nullptr);
                            std::string utf8(n > 0 ? n - 1 : 0, 0);
                            if (n > 1) WideCharToMultiByte(CP_UTF8, 0, raw, -1, &utf8[0], n, nullptr, nullptr);
                            CoTaskMemFree(raw);
                            if (onMessage) onMessage(utf8);
                        }
                        return S_OK;
                    });
                    EventRegistrationToken tok{};
                    webview_->add_WebMessageReceived(msgHandler, &tok);
                    msgHandler->Release();

                    ResizeWebView();
                    ctrl_->put_IsVisible(FALSE);
                    webview_->NavigateToString(html_.c_str());
                    ready_ = true;
                    if (onReady) onReady();
                }
                return S_OK;
            });
            env_->CreateCoreWebView2Controller(hwnd, ctrlHandler);
            ctrlHandler->Release();
            return S_OK;
        });

        HRESULT hr = fnCreate(true, 0, userData.c_str(), nullptr, envHandler);
        envHandler->Release();
        return SUCCEEDED(hr);
    }

    // Destroy main panel & release WebView2 completely -> Edge child processes exit cleanly!
    void CloseAndRelease() {
        generation_++;
        ready_ = false;
        if (webview_) { webview_->Release(); webview_ = nullptr; }
        if (ctrl_) { ctrl_->Close(); ctrl_->Release(); ctrl_ = nullptr; }
        if (env_) { env_->Release(); env_ = nullptr; }
        if (hwnd && IsWindow(hwnd)) {
            KillTimer(hwnd, 9001);
            HWND h = hwnd;
            hwnd = nullptr;
            DestroyWindow(h);
        }
    }

    void PostJson(const std::string& jsonUtf8) {
        if (!webview_ || !ready_) return;
        int n = MultiByteToWideChar(CP_UTF8, 0, jsonUtf8.data(), (int)jsonUtf8.size(), nullptr, 0);
        std::wstring w(n, 0);
        if (n > 0) MultiByteToWideChar(CP_UTF8, 0, jsonUtf8.data(), (int)jsonUtf8.size(), &w[0], n);
        webview_->PostWebMessageAsJson(w.c_str());
    }

    void RevealIfHidden() {
        if (!hwnd || !IsWindow(hwnd)) return;
        KillTimer(hwnd, 9001);
        if (ctrl_) {
            ResizeWebView();
            ctrl_->put_IsVisible(TRUE);
        }
        if (!shown_) {
            shown_ = true;
            ShowWindow(hwnd, SW_SHOW);
            UpdateWindow(hwnd);
            SetForegroundWindow(hwnd);
        }
    }

    void StartWindowDrag() {
        if (!hwnd) return;
        if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) return;
        POINT pt{};
        GetCursorPos(&pt);
        ReleaseCapture();
        SendMessageW(hwnd, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, MAKELPARAM(pt.x, pt.y));
    }

    void ResizeWebView() {
        if (!ctrl_ || !hwnd) return;
        RECT rc{};
        GetClientRect(hwnd, &rc);
        ctrl_->put_Bounds(rc);
    }

private:
    HMODULE hDll_ = nullptr;
    ICoreWebView2Environment* env_ = nullptr;
    ICoreWebView2Controller* ctrl_ = nullptr;
    ICoreWebView2* webview_ = nullptr;
    std::wstring html_;
    bool ready_ = false;
    bool shown_ = false;
    int generation_ = 0;

    static LRESULT CALLBACK StaticWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        WebViewHost* self = reinterpret_cast<WebViewHost*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = reinterpret_cast<WebViewHost*>(cs->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            return TRUE;
        }
        if (self) {
            switch (msg) {
                case WM_NCCALCSIZE:
                    if (wp == TRUE) return 0; // Remove white system titlebar while keeping Win11 round corners & shadow
                    break;
                case WM_NCHITTEST: {
                    POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
                    ScreenToClient(h, &pt);
                    RECT rc{}; GetClientRect(h, &rc);
                    const int b = 6;
                    bool L = pt.x < b, R = pt.x >= rc.right - b, T = pt.y < b, B = pt.y >= rc.bottom - b;
                    if (T && L) return HTTOPLEFT;
                    if (T && R) return HTTOPRIGHT;
                    if (B && L) return HTBOTTOMLEFT;
                    if (B && R) return HTBOTTOMRIGHT;
                    if (L) return HTLEFT;
                    if (R) return HTRIGHT;
                    if (T) return HTTOP;
                    if (B) return HTBOTTOM;
                    return HTCLIENT;
                }
                case WM_GETMINMAXINFO: {
                    auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
                    mmi->ptMinTrackSize.x = 1040;
                    mmi->ptMinTrackSize.y = 560;
                    return 0;
                }
                case WM_SIZE:
                    self->ResizeWebView();
                    return 0;
                case WM_ERASEBKGND:
                    return 1;
                case WM_TIMER:
                    if (wp == 9001) {
                        self->RevealIfHidden();
                        return 0;
                    }
                    break;
                case WM_CLOSE:
                    self->CloseAndRelease();
                    if (self->onClosed) self->onClosed();
                    return 0;
            }
        }
        return DefWindowProcW(h, msg, wp, lp);
    }
};

} // namespace keyveil
