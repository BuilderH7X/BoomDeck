#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <objbase.h>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include "AudioEngine.h"
#include "VfxRenderer.h"
#include "AppState.h"
#include "UiRenderer.h"

#include <algorithm>
#include <filesystem>
#include <chrono>
#include <string>

namespace fs = std::filesystem;

static ID3D11Device*           g_pd3dDevice = nullptr;
static ID3D11DeviceContext*    g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*         g_pSwapChain = nullptr;
static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
static bd::AppState*           g_appState = nullptr;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

static void CleanupRenderTarget() {
    if (g_mainRenderTargetView) {
        g_mainRenderTargetView->Release();
        g_mainRenderTargetView = nullptr;
    }
}

static bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
        &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED) {
        res = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
            &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    }
    if (res != S_OK) return false;
    CreateRenderTarget();
    return true;
}

static void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain)        { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice)        { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(sz > 0 ? sz - 1 : 0, '\0');
    if (sz > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), sz, nullptr, nullptr);
    return out;
}

static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 1000;
            mmi->ptMinTrackSize.y = 660;
            return 0;
        }

        case WM_SIZE:
            if (g_pd3dDevice != nullptr && wParam != SIZE_MINIMIZED) {
                CleanupRenderTarget();
                g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
                CreateRenderTarget();
            }
            return 0;

        case WM_DROPFILES: {
            if (g_appState) {
                HDROP hDrop = reinterpret_cast<HDROP>(wParam);
                UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
                int added = 0;
                for (UINT i = 0; i < count; ++i) {
                    wchar_t pathW[MAX_PATH * 2]{};
                    if (DragQueryFileW(hDrop, i, pathW, MAX_PATH * 2)) {
                        fs::path fp(pathW);
                        std::string p = WideToUtf8(pathW);
                        std::error_code ec;
                        if (fs::is_directory(fp, ec)) {
                            added += g_appState->addSoundFolder(p);
                        } else {
                            std::string ext = WideToUtf8(fp.extension().wstring());
                            for (auto& ch : ext) ch = (char)tolower((unsigned char)ch);
                            bool isImg = (ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
                                          ext == ".bmp" || ext == ".gif" || ext == ".tga");
                            if (isImg) {
                                if (!g_appState->editingSoundId.empty()) {
                                    g_appState->setSoundImage(g_appState->editingSoundId, p);
                                } else if (!g_appState->playback.activeSoundId.empty()) {
                                    g_appState->setSoundImage(g_appState->playback.activeSoundId, p);
                                } else {
                                    g_appState->addToast("Right-click a card -> Set Cover Image (or open Edit & drop image)!",
                                                         bd::GetThemePalette(g_appState->theme).primary, 3.2f);
                                }
                            } else if (g_appState->addSoundFile(p, false)) {
                                ++added;
                            }
                        }
                    }
                }
                if (added > 0) {
                    g_appState->addToast("Dropped " + std::to_string(added) + " sound(s)!",
                                         bd::GetThemePalette(g_appState->theme).primary, 3.0f);
                }
                DragFinish(hDrop);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (g_appState && !ImGui::GetIO().WantTextInput) {
                if (wParam == VK_SPACE) {
                    if (g_appState->playback.isPlaying) g_appState->audio.pauseToggle();
                    else if (auto* pl = g_appState->getActivePlaylist(); pl && !pl->sounds.empty()) {
                        g_appState->playSoundItem(pl->sounds[0]);
                    }
                    return 0;
                }
                if (wParam == VK_ESCAPE && g_appState->editingSoundId.empty() &&
                    !g_appState->showStatsModal && !g_appState->showVirtualCableModal) {
                    g_appState->stopAll();
                    return 0;
                }
                if (wParam == VK_LEFT && g_appState->playback.isPlaying) {
                    g_appState->audio.seek(g_appState->playback.positionSec - 5.0);
                    return 0;
                }
                if (wParam == VK_RIGHT && g_appState->playback.isPlaying) {
                    g_appState->audio.seek(g_appState->playback.positionSec + 5.0);
                    return 0;
                }
            }
            break;

        case WM_SYSCOMMAND:
            if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
            break;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    ImGui_ImplWin32_EnableDpiAwareness();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Get exe directory for portable data & starter sounds
    wchar_t exePathW[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePathW, MAX_PATH);
    std::string appDir = fs::path(WideToUtf8(exePathW)).parent_path().string();

    HICON appIcon = LoadIconW(hInstance, L"IDI_APP_ICON");
    WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInstance,
                   appIcon, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr,
                   L"BoomDeckWndClass", appIcon};
    RegisterClassExW(&wc);

    int winW = 1380;
    int winH = 840;
    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    std::string verUtf8 = bd::kAppVersion;
    std::wstring titleW = L"BOOMDECK v" + std::wstring(verUtf8.begin(), verUtf8.end()) + L" — VFX Bass-Boosted Soundpad";
    HWND hwnd = CreateWindowW(wc.lpszClassName, titleW.c_str(),
                              WS_OVERLAPPEDWINDOW,
                              (scrW - winW) / 2, (scrH - winH) / 2, winW, winH,
                              nullptr, nullptr, hInstance, nullptr);

    // Enable Windows 11/10 dark title bar
    BOOL useDark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &useDark, sizeof(useDark));

    // Enable Drag & Drop of audio files & folders!
    DragAcceptFiles(hwnd, TRUE);

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        UnregisterClassW(wc.lpszClassName, hInstance);
        CoUninitialize();
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    // Dear ImGui setup
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    // Core subsystems
    bd::AudioEngine audio;
    audio.initialize();

    bd::VfxRenderer vfx;
    vfx.initialize(g_pd3dDevice, g_pd3dDeviceContext);

    bd::AppState appState(audio, vfx);
    appState.images.initialize(g_pd3dDevice);
    g_appState = &appState;
    appState.initialize(appDir);

    bd::UiRenderer ui;
    ui.setupStyleAndFonts();

    auto lastTime = std::chrono::steady_clock::now();
    bool done = false;

    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        auto now = std::chrono::steady_clock::now();
        float dt = std::clamp(std::chrono::duration<float>(now - lastTime).count(), 0.001f, 0.05f);
        lastTime = now;

        RECT rc{};
        GetClientRect(hwnd, &rc);
        float w = static_cast<float>(rc.right - rc.left);
        float h = static_cast<float>(rc.bottom - rc.top);
        if (w < 10.f || h < 10.f) {
            Sleep(16);
            continue;
        }

        appState.update(dt);
        if (appState.requestQuit) {
            done = true;
            break;
        }

        // Render GPU background VFX shader first
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        const float clearColor[4] = {0.03f, 0.04f, 0.08f, 1.0f};
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clearColor);
        vfx.renderBackgroundShader(g_pd3dDeviceContext, w, h);

        // Render ImGui + DrawList VFX on top
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ui.render(appState, hwnd, w, h);

        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0); // silky smooth VSync
    }

    appState.save();
    g_appState = nullptr;
    appState.images.shutdown();
    vfx.shutdown();
    audio.shutdown();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, hInstance);
    CoUninitialize();
    return 0;
}
