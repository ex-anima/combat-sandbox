#include "arena.h"
#include "episode.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace exanima::sandbox {
namespace {

constexpr int hudHeight = 94;
constexpr int canvasHeight = arenaHeight + hudHeight;
constexpr COLORREF background = RGB(9, 14, 24);
constexpr COLORREF field = RGB(17, 25, 39);
constexpr COLORREF grid = RGB(28, 40, 54);
constexpr COLORREF cyan = RGB(99, 218, 211);
constexpr COLORREF red = RGB(249, 122, 128);
constexpr COLORREF amber = RGB(250, 197, 105);
constexpr COLORREF muted = RGB(171, 187, 205);
constexpr COLORREF white = RGB(237, 246, 250);

void fill(HDC dc, int left, int top, int right, int bottom, COLORREF color) {
    SetDCBrushColor(dc, color);
    const RECT bounds{left, top, right, bottom};
    FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void text(HDC dc, int x, int y, const std::wstring& value, COLORREF color = white) {
    SetTextColor(dc, color);
    TextOutW(dc, x, y, value.c_str(), static_cast<int>(value.size()));
}

void circle(HDC dc, Vec2 position, int radius, COLORREF color, bool solid) {
    SetDCPenColor(dc, color);
    SetDCBrushColor(dc, color);
    const auto old = SelectObject(dc, GetStockObject(solid ? DC_BRUSH : HOLLOW_BRUSH));
    const int x = static_cast<int>(position.x);
    const int y = static_cast<int>(position.y) + hudHeight;
    Ellipse(dc, x - radius, y - radius, x + radius, y + radius);
    SelectObject(dc, old);
}

void phaseMeter(HDC dc, Vec2 position, int ticks, int maxTicks, COLORREF color) {
    const int left = static_cast<int>(position.x) - 24;
    const int top = static_cast<int>(position.y) + hudHeight - 39;
    const int width = 48 * std::min(ticks, maxTicks) / maxTicks;
    fill(dc, left, top, left + 48, top + 4, background);
    fill(dc, left, top, left + width, top + 4, color);
}

void drawArena(HDC dc, const RECT& client, const State& s, std::uint32_t seed,
               bool recording, bool ready) {
    fill(dc, 0, 0, client.right, client.bottom, background);
    SetMapMode(dc, MM_ISOTROPIC);
    SetWindowExtEx(dc, arenaWidth, canvasHeight, nullptr);
    SetViewportExtEx(dc, client.right, client.bottom, nullptr);
    SIZE viewport{};
    GetViewportExtEx(dc, &viewport);
    SetViewportOrgEx(dc, (client.right - viewport.cx) / 2, (client.bottom - viewport.cy) / 2, nullptr);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    SelectObject(dc, GetStockObject(DC_PEN));

    fill(dc, 0, 0, arenaWidth, canvasHeight, background);
    fill(dc, 0, hudHeight, arenaWidth, canvasHeight, field);
    for (int x = 0; x < arenaWidth; x += 40) {
        fill(dc, x, hudHeight, x + 1, canvasHeight, grid);
    }
    for (int y = hudHeight; y < canvasHeight; y += 40) {
        fill(dc, 0, y, arenaWidth, y + 1, grid);
    }
    fill(dc, 0, hudHeight, arenaWidth, hudHeight + 2, muted);
    text(dc, 22, 12, L"PLAYER  " + std::to_wstring(s.player.health) + L" HP", cyan);
    text(dc, 580, 12, L"OPPONENT  " + std::to_wstring(s.enemy.health) + L" HP", red);
    fill(dc, 22, 35, 222, 43, grid);
    fill(dc, 580, 35, 780, 43, grid);
    fill(dc, 22, 35, 22 + s.player.health * 200 / playerMaxHealth, 43, cyan);
    fill(dc, 580, 35, 580 + s.enemy.health * 200 / enemyMaxHealth, 43, red);
    text(dc, 270, 19, L"Seed " + std::to_wstring(seed) + L"   |   Tick " + std::to_wstring(s.tick));
    if (recording) {
        text(dc, 460, 19, L"REC", amber);
    }
    if (s.outcome == Outcome::Active && !ready) {
        if (s.enemyWindup > 0) {
            text(dc, 270, 36, L"WINDUP - step outside the ring", amber);
        } else if (s.enemyRecovery > 0) {
            text(dc, 270, 36, L"RECOVERY - approach or keep firing", cyan);
        } else {
            text(dc, 270, 36, L"Keep distance or draw an attack", muted);
        }
    }
    text(dc, 22, 58, L"WASD Move", muted);
    text(dc, 132, 58, L"J Melee", s.meleeCooldown == 0 ? white : muted);
    text(dc, 223, 58, L"K Ranged", s.rangedCooldown == 0 ? white : muted);
    text(dc, 320, 58, L"L Parry", s.parryCooldown == 0 ? white : muted);
    text(dc, 405, 58, L"Space Dodge", s.dodgeCooldown == 0 ? white : muted);
    text(dc, 570, 58, L"R Restart    Esc Exit", muted);

    IntersectClipRect(dc, 0, hudHeight, arenaWidth, canvasHeight);
    if (s.enemyWindup > 0 && s.outcome == Outcome::Active) {
        circle(dc, s.enemy.position, static_cast<int>(enemyAttackRange), amber, false);
        phaseMeter(dc, s.enemy.position, spacingWindupTicks - s.enemyWindup, spacingWindupTicks, amber);
    } else if (s.enemyRecovery > 0 && s.outcome == Outcome::Active) {
        circle(dc, s.enemy.position, 31, cyan, false);
        phaseMeter(dc, s.enemy.position, s.enemyRecovery, spacingRecoveryMaxTicks, cyan);
    }
    if (s.player.health > 0) {
        circle(dc, s.player.position, 15, cyan, true);
        if (s.parryTicks > 0 || s.dodgeTicks > 0) {
            circle(dc, s.player.position, 22, s.parryTicks > 0 ? amber : cyan, false);
        }
    }
    if (s.enemy.health > 0) {
        circle(dc, s.enemy.position, 18, s.enemyWindup > 0 ? amber : red, true);
    }
    if (s.projectile.ticks > 0) {
        circle(dc, s.projectile.position, 5, white, true);
    }
    if (ready || s.outcome != Outcome::Active) {
        fill(dc, 270, 309, 530, 403, background);
        const bool won = s.outcome == Outcome::Won;
        if (ready) {
            text(dc, 343, 330, L"EX ANIMA ARENA", cyan);
            text(dc, 338, 365, L"Press Enter to start", muted);
        } else {
            text(dc, 369, 330, won ? L"VICTORY" : L"DEFEAT", won ? cyan : red);
            text(dc, 315, 365, L"Press R to replay this seed", muted);
        }
    }
}

void paint(HWND window, const State& s, std::uint32_t seed, bool recording, bool ready) {
    PAINTSTRUCT info{};
    const HDC target = BeginPaint(window, &info);
    RECT client{};
    GetClientRect(window, &client);
    if (client.right > 0 && client.bottom > 0) {
        const HDC buffer = CreateCompatibleDC(target);
        const HBITMAP bitmap = buffer ? CreateCompatibleBitmap(target, client.right, client.bottom) : nullptr;
        if (bitmap) {
            const auto previous = SelectObject(buffer, bitmap);
            const int saved = SaveDC(buffer);
            drawArena(buffer, client, s, seed, recording, ready);
            RestoreDC(buffer, saved);
            BitBlt(target, 0, 0, client.right, client.bottom, buffer, 0, 0, SRCCOPY);
            SelectObject(buffer, previous);
            DeleteObject(bitmap);
        } else {
            const int saved = SaveDC(target);
            drawArena(target, client, s, seed, recording, ready);
            RestoreDC(target, saved);
        }
        if (buffer) {
            DeleteDC(buffer);
        }
    }
    EndPaint(window, &info);
}

class PlayerSession {
public:
    PlayerSession(std::uint32_t seed, const std::filesystem::path& recording)
        : arena_(seed), seed_(seed), recording_(recording) {
        if (!recording_.empty()) {
            createRecordingDirectory(recording_);
            startRecording();
        }
    }

    LRESULT handle(HWND window, UINT message, WPARAM key, LPARAM flags);

private:
    using Clock = std::chrono::steady_clock;
    static constexpr double tickSeconds = 1.0 / tickRate;

    void startRecording() {
        log_.emplace(recording_, ++episode_, seed_, "human");
    }

    void finishRecording(std::string_view reason) {
        if (log_) {
            log_->finish(arena_.state(), reason);
            log_.reset();
        }
    }

    void restart() {
        finishRecording("restart");
        arena_ = Arena(seed_);
        ready_ = true;
        elapsed_ = 0;
        lastFrame_ = Clock::now();
        action_ = Action::None;
        if (!recording_.empty()) {
            startRecording();
        }
    }

    void update() {
        const auto now = Clock::now();
        if (focused_ && !ready_ && arena_.state().outcome == Outcome::Active) {
            elapsed_ += std::min(std::chrono::duration<double>(now - lastFrame_).count(), 0.25);
        }
        lastFrame_ = now;
        while (elapsed_ >= tickSeconds && arena_.state().outcome == Outcome::Active) {
            elapsed_ -= tickSeconds;
            const State before = arena_.state();
            const Input input{static_cast<int>(right_) - static_cast<int>(left_),
                              static_cast<int>(down_) - static_cast<int>(up_), action_};
            action_ = Action::None;
            const auto step = arena_.advance(input);
            if (log_) {
                log_->frame(before, input, step, arena_.state());
            }
            if (step.outcome != Outcome::Active) {
                finishRecording("stopped");
            }
        }
    }

    void keyChanged(WPARAM key, bool pressed, bool repeated);

    Arena arena_;
    std::uint32_t seed_;
    std::filesystem::path recording_;
    std::optional<EpisodeLog> log_;
    unsigned episode_ = 0;
    Clock::time_point lastFrame_ = Clock::now();
    double elapsed_ = 0;
    bool ready_ = true;
    bool focused_ = false;
    bool up_ = false;
    bool down_ = false;
    bool left_ = false;
    bool right_ = false;
    Action action_ = Action::None;
};

void PlayerSession::keyChanged(WPARAM key, bool pressed, bool repeated) {
    switch (key) {
    case 'W': up_ = pressed; return;
    case 'S': down_ = pressed; return;
    case 'A': left_ = pressed; return;
    case 'D': right_ = pressed; return;
    }
    if (!pressed || repeated) {
        return;
    }
    if (key == 'R') {
        restart();
        return;
    }
    if (ready_) {
        if (key == VK_RETURN) {
            ready_ = false;
            lastFrame_ = Clock::now();
        }
        return;
    }
    switch (key) {
    case 'J': action_ = Action::Melee; break;
    case 'K': action_ = Action::Ranged; break;
    case 'L': action_ = Action::Parry; break;
    case VK_SPACE: action_ = Action::Dodge; break;
    }
}

LRESULT PlayerSession::handle(HWND window, UINT message, WPARAM key, LPARAM flags) {
    switch (message) {
    case WM_SETFOCUS:
        focused_ = true;
        lastFrame_ = Clock::now();
        return 0;
    case WM_KILLFOCUS:
        focused_ = false;
        up_ = down_ = left_ = right_ = false;
        action_ = Action::None;
        return 0;
    case WM_KEYDOWN:
        if (key == VK_ESCAPE) {
            SendMessageW(window, WM_CLOSE, 0, 0);
        } else {
            keyChanged(key, true, (flags & (1L << 30)) != 0);
        }
        return 0;
    case WM_KEYUP:
        keyChanged(key, false, false);
        return 0;
    case WM_TIMER:
        update();
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_PAINT:
        paint(window, arena_.state(), seed_, log_.has_value(), ready_);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_GETMINMAXINFO: {
        const auto size = reinterpret_cast<MINMAXINFO*>(flags);
        size->ptMinTrackSize = {650, 510};
        return 0;
    }
    case WM_CLOSE:
        finishRecording("stopped");
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        KillTimer(window, 1);
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, key, flags);
    }
}

LRESULT CALLBACK dispatch(HWND window, UINT message, WPARAM key, LPARAM flags) {
    if (message == WM_NCCREATE) {
        const auto fields = reinterpret_cast<const CREATESTRUCTW*>(flags);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(fields->lpCreateParams));
    }
    const auto session = reinterpret_cast<PlayerSession*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    try {
        return session ? session->handle(window, message, key, flags)
                       : DefWindowProcW(window, message, key, flags);
    } catch (const std::exception& error) {
        std::cerr << "Sandbox: " << error.what() << '\n';
        DestroyWindow(window);
        PostQuitMessage(1);
        return 0;
    }
}

}  // namespace

int playWindow(std::uint32_t seed, const std::filesystem::path& recording) {
    PlayerSession session(seed, recording);
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = dispatch;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.lpszClassName = L"ExAnimaSandbox";
    if (!RegisterClassW(&windowClass)) {
        throw std::runtime_error("Cannot register the Sandbox window");
    }
    RECT windowRect{0, 0, arenaWidth, canvasHeight};
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);
    const HWND window = CreateWindowExW(0, windowClass.lpszClassName, L"Ex Anima Combat Sandbox",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, windowRect.right - windowRect.left,
        windowRect.bottom - windowRect.top, nullptr, nullptr, instance, &session);
    if (!window) {
        throw std::runtime_error("Cannot create the Sandbox window");
    }
    if (!SetTimer(window, 1, 10, nullptr)) {
        DestroyWindow(window);
        throw std::runtime_error("Cannot start the Sandbox timer");
    }
    ShowWindow(window, SW_SHOWNORMAL);
    MSG message{};
    int read = 0;
    while ((read = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (read < 0) {
        throw std::runtime_error("Cannot read the Sandbox message queue");
    }
    return static_cast<int>(message.wParam);
}

}  // namespace exanima::sandbox
