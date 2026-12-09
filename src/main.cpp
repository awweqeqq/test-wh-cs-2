// ============================================================================
//  CS2 external wallhack (external, read-only)
//  Overlay: transparent click-through Win32 window + D3D11 + ImGui.
// ============================================================================
#include <Windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <mmsystem.h>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cmath>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include "offsets.hpp"
#include "process.hpp"
#include "sdk.hpp"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "winmm.lib")

// ---- ImGui Win32 message handler ----
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {

constexpr wchar_t kOverlayClass[] = L"CS2OverlayWindow";
constexpr wchar_t kOverlayTitle[] = L"CS2 WH";

ID3D11Device*           g_device        = nullptr;
ID3D11DeviceContext*    g_context       = nullptr;
IDXGISwapChain*         g_swapChain     = nullptr;
ID3D11RenderTargetView* g_renderTarget  = nullptr;
HWND                    g_overlay       = nullptr;
HWND                    g_game          = nullptr;

Process                 g_process;
std::mutex              g_dataMutex;
std::vector<PlayerData> g_players;
float                   g_viewMatrix[16]{};
std::atomic<bool>       g_running{ false };
std::atomic<bool>       g_attached{ false };
std::atomic<int>        g_playerCount{ 0 };

int g_screenW = 1920, g_screenH = 1080;

// --- Настройки (переключаются клавишами / из меню) ---
bool  g_showBox     = true;
bool  g_showHealth  = true;
bool  g_showDistance = false;
bool  g_teamCheck   = true;
bool  g_interactive = false; // false => click-through
DWORD g_toggleKeyState = 0;
DWORD g_homeKeyState = 0;

// Вкл/выкл прокликивание окна оверлея (для работы с меню мышью).
void ApplyClickThrough() {
    if (!g_overlay) return;
    LONG_PTR ex = GetWindowLongPtrW(g_overlay, GWL_EXSTYLE);
    if (g_interactive)
        ex &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
    else
        ex |= WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_overlay, GWL_EXSTYLE, ex);
}

// ---------------------------------------------------------------------------
//  Окно оверлея
// ---------------------------------------------------------------------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool CreateOverlayWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = GetModuleHandleW(nullptr);
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kOverlayClass;
    if (!RegisterClassExW(&wc)) return false;

    // Прозрачный, поверх всех, click-through, не показывается на панели задач.
    // WS_EX_LAYERED не используем — прозрачность идёт через DWM (per-pixel alpha).
    g_overlay = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW,
        kOverlayClass, kOverlayTitle,
        WS_POPUP,
        0, 0, g_screenW, g_screenH,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_overlay) return false;

    // Прозрачность: весь клиентский регион через DWM
    MARGINS margins = { -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(g_overlay, &margins);
    ShowWindow(g_overlay, SW_SHOWDEFAULT);
    UpdateWindow(g_overlay);
    return true;
}

bool CreateD3D() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount        = 2;
    sd.BufferDesc.Width   = g_screenW;
    sd.BufferDesc.Height  = g_screenH;
    sd.BufferDesc.Format  = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator   = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage  = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = g_overlay;
    sd.SampleDesc.Count = 1;
    sd.Windowed     = TRUE;
    sd.SwapEffect   = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL level{};
    if (FAILED(D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            nullptr, 0, D3D11_SDK_VERSION,
            &sd, &g_swapChain, &g_device, &level, &g_context)))
        return false;

    ID3D11Texture2D* backbuffer = nullptr;
    g_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backbuffer);
    g_device->CreateRenderTargetView(backbuffer, nullptr, &g_renderTarget);
    backbuffer->Release();

    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(g_overlay);
    ImGui_ImplDX11_Init(g_device, g_context);
    return true;
}

void DestroyD3D() {
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (g_renderTarget) g_renderTarget->Release();
    if (g_swapChain)    g_swapChain->Release();
    if (g_context)      g_context->Release();
    if (g_device)       g_device->Release();
}

// ---------------------------------------------------------------------------
//  Привязка к игре: окно + размер
// ---------------------------------------------------------------------------
void AlignToGame() {
    g_game = FindWindowW(L"SDL_app", L"Counter-Strike 2");
    if (!g_game) return;

    RECT rect{};
    GetClientRect(g_game, &rect);
    POINT topLeft{ rect.left, rect.top };
    ClientToScreen(g_game, &topLeft);

    const int w = rect.right - rect.left;
    const int h = rect.bottom - rect.top;
    if (w <= 0 || h <= 0) return;

    if (w != g_screenW || h != g_screenH) {
        g_screenW = w; g_screenH = h;
        if (g_swapChain) {
            if (g_renderTarget) { g_renderTarget->Release(); g_renderTarget = nullptr; }
            g_swapChain->ResizeBuffers(0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, 0);
            ID3D11Texture2D* backbuffer = nullptr;
            if (SUCCEEDED(g_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backbuffer))) {
                g_device->CreateRenderTargetView(backbuffer, nullptr, &g_renderTarget);
                backbuffer->Release();
            }
        }
    }
    SetWindowPos(g_overlay, HWND_TOPMOST, topLeft.x, topLeft.y, w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

// ---------------------------------------------------------------------------
//  Поток чтения памяти игры
// ---------------------------------------------------------------------------
void ReaderLoop() {
    while (g_running) {
        if (!g_process.Valid()) {
            if (!g_process.Attach(L"cs2.exe")) {
                g_attached = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                continue;
            }
            g_attached = true;
        }

        const std::uintptr_t client = g_process.Base();
        const std::uintptr_t entityList = g_process.Read<std::uintptr_t>(client + off::dwEntityList);
        const std::uintptr_t localPawn  = g_process.Read<std::uintptr_t>(client + off::dwLocalPlayerPawn);

        float matrix[16]{};
        for (int i = 0; i < 16; ++i)
            matrix[i] = g_process.Read<float>(client + off::dwViewMatrix + i * sizeof(float));

        int localTeam = 0;
        Vector3 localOrigin{};
        if (localPawn)
            localTeam = g_process.Read<int>(localPawn + off::m_iTeamNum);
        if (localPawn)
            localOrigin = g_process.Read<Vector3>(localPawn + off::m_vOldOrigin);

        std::vector<PlayerData> list;
        if (entityList) {
            for (int i = 1; i < off::kMaxPlayers; ++i) {
                const std::uintptr_t chunk = g_process.Read<std::uintptr_t>(
                    entityList + 0x10 + 8 * (i >> 9));
                if (!chunk) continue;
                const std::uintptr_t entity = g_process.Read<std::uintptr_t>(
                    chunk + 8 * (i & 0x1FF));
                if (!entity || entity == localPawn) continue;

                const int health = g_process.Read<int>(entity + off::m_iHealth);
                if (health <= 0 || health > 100) continue;

                const std::uint8_t lifeState = g_process.Read<std::uint8_t>(entity + off::m_lifeState);
                if (lifeState != 0) continue;

                const int team = g_process.Read<int>(entity + off::m_iTeamNum);
                if (g_teamCheck && team == localTeam) continue;

                PlayerData p{};
                p.origin  = g_process.Read<Vector3>(entity + off::m_vOldOrigin);
                p.health  = health;
                p.team    = team;
                p.alive   = true;
                const float dx = p.origin.x - localOrigin.x;
                const float dy = p.origin.y - localOrigin.y;
                const float dz = p.origin.z - localOrigin.z;
                const float distUnits = std::sqrt(dx * dx + dy * dy + dz * dz);
                p.distance = static_cast<int>(distUnits / 52.5f); // юниты -> метры
                list.push_back(p);
            }
        }

        {
            std::lock_guard<std::mutex> lock(g_dataMutex);
            g_players.swap(list);
            std::memcpy(g_viewMatrix, matrix, sizeof(matrix));
            g_playerCount = static_cast<int>(g_players.size());
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
}

// ---------------------------------------------------------------------------
//  Отрисовка ESP
// ---------------------------------------------------------------------------
ImU32 TeamColor(int team) {
    // 2 = T (оранжевый), 3 = CT (голубой)
    return team == 2 ? IM_COL32(255, 140, 0, 220) : IM_COL32(80, 180, 255, 220);
}

void DrawESP() {
    std::vector<PlayerData> players;
    float matrix[16];
    {
        std::lock_guard<std::mutex> lock(g_dataMutex);
        players = g_players;
        std::memcpy(matrix, g_viewMatrix, sizeof(matrix));
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const int w = g_screenW, h = g_screenH;

    for (const auto& p : players) {
        Vector3 headPos = { p.origin.x, p.origin.y, p.origin.z + off::kHeadOffset };
        Vector2 screenTop{}, screenBottom{};
        if (!WorldToScreen(headPos, screenTop, matrix, w, h)) continue;
        if (!WorldToScreen(p.origin, screenBottom, matrix, w, h)) continue;

        const float height = screenBottom.y - screenTop.y;
        const float width  = height * 0.45f;
        const float left   = screenTop.x - width * 0.5f;
        const float right  = screenTop.x + width * 0.5f;
        const ImU32 color  = TeamColor(p.team);

        if (g_showBox) {
            draw->AddRect(ImVec2(left, screenTop.y), ImVec2(right, screenBottom.y),
                          color, 0.0f, 0, 1.5f);
        }

        if (g_showHealth) {
            const float barHeight = height * (p.health / 100.0f);
            const float barX = left - 4.0f;
            draw->AddRectFilled(ImVec2(barX, screenTop.y),
                                ImVec2(barX + 2.0f, screenBottom.y),
                                IM_COL32(0, 0, 0, 180));
            draw->AddRectFilled(ImVec2(barX, screenBottom.y - barHeight),
                                ImVec2(barX + 2.0f, screenBottom.y),
                                IM_COL32(0, 220, 0, 220));
        }

        if (g_showDistance) {
            char text[32];
            std::snprintf(text, sizeof(text), "%dm", p.distance);
            draw->AddText(ImVec2(left, screenBottom.y + 2.0f), color, text);
        }
    }
}

// ---------------------------------------------------------------------------
//  Главный цикл
// ---------------------------------------------------------------------------
int Run() {
    if (!CreateOverlayWindow()) return 1;
    if (!CreateD3D()) return 1;

    g_running = true;
    std::thread reader(ReaderLoop);

    MSG msg{};
    while (g_running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        // Горячая клавиша: INSERT — вкл/выкл ESP
        const DWORD key = GetAsyncKeyState(VK_INSERT);
        if ((key & 0x8000) && !g_toggleKeyState) g_showBox = !g_showBox;
        g_toggleKeyState = key & 0x8000;

        // HOME — режим взаимодействия с меню (клики мышью)
        const DWORD home = GetAsyncKeyState(VK_HOME);
        if ((home & 0x8000) && !g_homeKeyState) {
            g_interactive = !g_interactive;
            ApplyClickThrough();
        }
        g_homeKeyState = home & 0x8000;

        // END — выход
        if (GetAsyncKeyState(VK_END) & 0x8000) break;

        AlignToGame();

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        DrawESP();

        // Меню статуса
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::Begin("CS2 WH", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("Attached: %s", g_attached ? "YES" : "no");
        ImGui::Text("Players:  %d", g_playerCount.load());
        ImGui::Checkbox("Boxes", &g_showBox);
        ImGui::Checkbox("Health", &g_showHealth);
        ImGui::Checkbox("Distance", &g_showDistance);
        ImGui::Checkbox("Team filter", &g_teamCheck);
        ImGui::Text("INSERT esp | HOME interactive | END exit");
        ImGui::End();

        ImGui::Render();

        const float clear[4] = { 0.f, 0.f, 0.f, 0.f };
        g_context->OMSetRenderTargets(1, &g_renderTarget, nullptr);
        g_context->ClearRenderTargetView(g_renderTarget, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swapChain->Present(1, 0);
    }

    g_running = false;
    if (reader.joinable()) reader.join();
    DestroyD3D();
    if (g_overlay) DestroyWindow(g_overlay);
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    // Немного увеличим точность таймера для плавности
    timeBeginPeriod(1);
    const int code = Run();
    timeEndPeriod(1);
    return code;
}