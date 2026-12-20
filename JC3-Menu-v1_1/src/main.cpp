// Just Cause 3 (64 bits, DirectX 11) - menu "Rebelde". Remendos baseados nas tabelas do Cheat Engine do usuário.
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "MinHook.h"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
#include "engine.h"

static char g_logPath[MAX_PATH];
static void Log(const char* f, ...) {
    FILE* fp = fopen(g_logPath, "a"); if (!fp) return;
    va_list a; va_start(a, f); vfprintf(fp, f, a); va_end(a); fputc('\n', fp); fclose(fp);
}
static std::string Fmt(const char* f, ...) { char b[256]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }

static bool g_open = false, g_compact = true, g_ready = false, g_uni = true;
static float S = 1.0f;
static ImFont* g_big = nullptr;
static HWND g_hwnd = nullptr;
static WNDPROC oWndProc;
static std::string g_toast; static float g_toastUntil = 0;
static void Toast(const std::string& t) { g_toast = t; g_toastUntil = (float)ImGui::GetTime() + 3.0f; }

// paleta "Rebelde": grafite, vermelho e amarelo
static const ImU32 cRed = IM_COL32(237, 58, 43, 255), cRedDark = IM_COL32(128, 24, 19, 255), cYellow = IM_COL32(255, 199, 26, 255),
                   cText = IM_COL32(242, 244, 246, 255), cDim = IM_COL32(140, 152, 166, 255), cBar = IM_COL32(21, 24, 29, 255);
static const ImVec4 kRed(0.93f, 0.23f, 0.17f, 1), kYellow(1.0f, 0.78f, 0.10f, 1), kDimV(0.55f, 0.60f, 0.65f, 1);

static void Theme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0; s.ChildRounding = 0; s.FrameRounding = 2; s.GrabRounding = 2;
    s.WindowBorderSize = 2; s.ChildBorderSize = 1; s.WindowPadding = {18, 16}; s.FramePadding = {10, 7}; s.ItemSpacing = {10, 9};
    auto c = s.Colors;
    c[ImGuiCol_WindowBg] = {0.055f, 0.063f, 0.078f, 0.96f};
    c[ImGuiCol_ChildBg] = {0.082f, 0.094f, 0.114f, 1};
    c[ImGuiCol_Border] = {0.93f, 0.23f, 0.17f, 0.85f};
    c[ImGuiCol_Text] = {0.95f, 0.96f, 0.97f, 1};
    c[ImGuiCol_FrameBg] = c[ImGuiCol_Button] = {0.14f, 0.16f, 0.19f, 1};
    c[ImGuiCol_FrameBgHovered] = c[ImGuiCol_ButtonHovered] = {0.28f, 0.14f, 0.13f, 1};
    c[ImGuiCol_FrameBgActive] = c[ImGuiCol_ButtonActive] = {0.50f, 0.15f, 0.12f, 1};
    c[ImGuiCol_Header] = {0.93f, 0.23f, 0.17f, 0.45f};
    c[ImGuiCol_HeaderHovered] = {0.93f, 0.23f, 0.17f, 0.25f};
    c[ImGuiCol_HeaderActive] = {0.93f, 0.23f, 0.17f, 0.60f};
    c[ImGuiCol_CheckMark] = kYellow;
    s.ScaleAllSizes(S);
}

static void DrawToast() {
    if (ImGui::GetTime() >= g_toastUntil) return;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y - 60 * S}, 0, {0.5f, 1});
    ImGui::Begin("##toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(kYellow, "%s", g_toast.c_str());
    ImGui::End();
}

// liga ou desliga um remendo e avisa se o trecho do jogo não foi encontrado
static void Toggle(eng::Cheat& c) {
    if (c.on) { eng::Disable(c); Log("Desligado: %s", c.name); return; }
    if (eng::Enable(c)) { Log("Ligado: %s", c.name); Toast(Fmt("Ligado: %s", c.name)); }
    else { Log("NÃO ENCONTRADO: %s", c.name); Toast(Fmt("Não achei \"%s\" nesta versão do jogo.", c.name)); }
}

// ───────────── modo compacto: teclado numérico, o jogo continua livre ─────────────
struct RowOut { std::string label, value; bool on = false, bad = false; };
static void Rows(int n, int sel, bool scroll, const std::function<void(int, RowOut&)>& fn, float top, float foot) {
    const float w = ImGui::GetWindowWidth(), H = ImGui::GetWindowHeight(), rowH = 40 * S;
    ImGui::SetCursorPos({0, top});
    ImGui::BeginChild("##rows", {w, H - top - foot}, 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    const float rw = ImGui::GetContentRegionAvail().x;
    ImGuiListClipper clip; clip.Begin(n, rowH);
    if (scroll && sel >= 0 && sel < n) clip.IncludeItemByIndex(sel);
    while (clip.Step())
        for (int r = clip.DisplayStart; r < clip.DisplayEnd; r++) {
            RowOut o; fn(r, o);
            ImGui::PushID(r);
            const ImVec2 q = ImGui::GetCursorScreenPos();
            ImGui::Dummy({rw, rowH});
            const bool sl = r == sel;
            if (sl) { dl->AddRectFilledMultiColor(q, {q.x + rw, q.y + rowH}, cRed, cRedDark, cRedDark, cRed); if (scroll) ImGui::SetScrollHereY(); }
            const float cy = q.y + rowH * 0.5f;
            // losango: amarelo quando ligado
            const ImU32 mk = o.on ? cYellow : (sl ? cText : cDim);
            dl->AddQuadFilled({q.x + 22 * S, cy - 6 * S}, {q.x + 28 * S, cy}, {q.x + 22 * S, cy + 6 * S}, {q.x + 16 * S, cy}, mk);
            dl->AddText({q.x + 42 * S, q.y + 10 * S}, sl ? cText : cText, o.label.c_str());
            if (!o.value.empty()) {
                const ImU32 vc = o.bad ? IM_COL32(255, 120, 100, 255) : (o.on ? (sl ? cText : cYellow) : (sl ? cText : cDim));
                dl->AddText({q.x + rw - ImGui::CalcTextSize(o.value.c_str()).x - 16 * S, q.y + 10 * S}, vc, o.value.c_str());
            }
            ImGui::PopID();
        }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

static int g_view = 0, g_grp = 0;
static void DrawCompact() {
    auto K = [](ImGuiKey k, bool rep = false) { return ImGui::IsKeyPressed(k, rep); };
    const bool enter = K(ImGuiKey_Keypad5) || K(ImGuiKey_Enter) || K(ImGuiKey_KeypadEnter);
    const bool up = K(ImGuiKey_Keypad8, true), down = K(ImGuiKey_Keypad2, true);
    const bool back = K(ImGuiKey_Keypad0) || K(ImGuiKey_KeypadDecimal);
    if (K(ImGuiKey_KeypadAdd)) { g_compact = false; return; }

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize({420 * S, 520 * S});
    ImGui::SetNextWindowPos({40 * S, io.DisplaySize.y * 0.5f}, ImGuiCond_Always, {0, 0.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("##compact", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    const ImVec2 p = ImGui::GetWindowPos(); const float w = ImGui::GetWindowWidth(), H = ImGui::GetWindowHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float top = 104 * S, foot = 84 * S;

    // cabeçalho: faixa vermelha inclinada com listras
    dl->AddRectFilled({p.x, p.y}, {p.x + w, p.y + 92 * S}, cBar);
    dl->AddQuadFilled({p.x, p.y}, {p.x + w * 0.74f, p.y}, {p.x + w * 0.66f, p.y + 92 * S}, {p.x, p.y + 92 * S}, cRed);
    for (int k = 0; k < 3; k++) {
        const float x0 = p.x + w * 0.70f + k * 16 * S;
        dl->AddQuadFilled({x0 + 8 * S, p.y}, {x0 + 14 * S, p.y}, {x0 + 6 * S, p.y + 92 * S}, {x0, p.y + 92 * S}, k == 0 ? cYellow : cRedDark);
    }
    dl->AddRectFilled({p.x, p.y + 92 * S}, {p.x + w, p.y + 95 * S}, cYellow);
    ImGui::SetCursorPos({18 * S, 12 * S});
    ImGui::PushFont(g_big); ImGui::TextUnformatted("JUST CAUSE 3"); ImGui::PopFont();
    ImGui::SetCursorPos({20 * S, 60 * S});
    ImGui::TextUnformatted(g_view == 0 ? "MENU DO REBELDE" : eng::kGroups[g_grp]);

    static int sel[2]; static int lastView = -1;
    const bool vc = lastView != g_view; lastView = g_view;
    const bool nav = vc || up || down;
    std::string desc, hint;
    auto& cs = eng::Cheats();
    if (g_view == 0) {
        const int n = 8;   // 6 grupos + desligar tudo + modo expandido
        if (up) sel[0] = (sel[0] + n - 1) % n;
        if (down) sel[0] = (sel[0] + 1) % n;
        Rows(n, sel[0], nav, [&](int i, RowOut& o) {
            if (i < 6) { int a; const int c = eng::GroupCount(i, &a); o.label = eng::kGroups[i]; o.value = Fmt("%d/%d", a, c); o.on = a > 0; }
            else if (i == 6) o.label = "Desligar tudo"; else o.label = "Modo expandido";
        }, top, foot);
        static const char* const hints[8] = {"Vida infinita e pontos de desafio.", "Munição, recarga, recuo e dispersão.", "Nitro infinito.", "Turbo e pontuação do wingsuit.",
            "Congelar cronômetros e combos.", "Desbloquear todos os mods.", "Desliga todos os remendos ligados.", "Painel completo com mouse."};
        desc = hints[sel[0]]; hint = "8/2 mover   5 abrir   0 fechar   + expandir";
        if (back) g_open = false;
        if (enter) { const int s0 = sel[0]; if (s0 < 6) { g_grp = s0; g_view = 1; sel[1] = 0; } else if (s0 == 6) { eng::DisableAll(); Toast("Tudo desligado."); } else g_compact = false; }
    } else {
        std::vector<eng::Cheat*> v;
        for (auto& c : cs) if (!strcmp(c.group, eng::kGroups[g_grp])) v.push_back(&c);
        const int n = (int)v.size();
        if (up) sel[1]--; if (down) sel[1]++;
        sel[1] = std::max(0, std::min(sel[1], n - 1));
        Rows(n, sel[1], nav, [&](int i, RowOut& o) {
            o.label = v[i]->name; o.on = v[i]->on;
            o.value = v[i]->status == 2 ? "não achado" : (v[i]->on ? "LIGADO" : "");
            o.bad = v[i]->status == 2;
        }, top, foot);
        if (n) {
            eng::Cheat& c = *v[sel[1]];
            desc = c.status == 2 ? std::string("Não encontrei este trecho nesta versão do jogo. ") + c.hint : std::string(c.hint);
            if (enter) Toggle(c);
        }
        hint = "8/2 mover   5 liga/desliga   0 voltar";
        if (back) g_view = 0;
    }
    dl->AddLine({p.x + 14 * S, p.y + H - foot}, {p.x + w - 14 * S, p.y + H - foot}, IM_COL32(70, 78, 90, 255));
    ImGui::SetCursorPos({16 * S, H - foot + 8 * S});
    ImGui::PushTextWrapPos(w - 16 * S); ImGui::TextColored(kDimV, "%s", desc.c_str()); ImGui::PopTextWrapPos();
    ImGui::SetWindowFontScale(0.85f);
    ImGui::SetCursorPos({16 * S, H - 28 * S});
    ImGui::TextColored(kYellow, "%s", hint.c_str());
    ImGui::SetWindowFontScale(1.0f);
    ImGui::End();
}

// ───────────── modo expandido: mouse ─────────────
static void DrawFull() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 120));
    ImGui::SetNextWindowSize({940 * S, 600 * S});
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::Begin("##full", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(g_big); ImGui::TextColored(kRed, "JUST CAUSE 3"); ImGui::PopFont();
    ImGui::SameLine(0, 14 * S); ImGui::TextColored(kYellow, "MENU DO REBELDE");
    ImGui::SameLine(ImGui::GetContentRegionMax().x - 330 * S);
    if (ImGui::Button("DESLIGAR TUDO", {150 * S, 0})) { eng::DisableAll(); Toast("Tudo desligado."); }
    ImGui::SameLine();
    if (ImGui::Button("COMPACTO [Tab]", {160 * S, 0}) || ImGui::IsKeyPressed(ImGuiKey_Tab, false)) g_compact = true;
    ImGui::Separator();
    static int g = 0;
    const float h = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("grp", {230 * S, h}, ImGuiChildFlags_AlwaysUseWindowPadding);
    for (int i = 0; i < 6; i++) {
        int a; const int c = eng::GroupCount(i, &a);
        const std::string l = Fmt("%s   %d/%d", eng::kGroups[i], a, c);
        if (ImGui::Selectable(l.c_str(), g == i, 0, {0, 34 * S})) g = i;
    }
    ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("chs", {0, h}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PushFont(g_big); ImGui::TextUnformatted(eng::kGroups[g]); ImGui::PopFont();
    ImGui::Separator();
    for (auto& c : eng::Cheats()) {
        if (strcmp(c.group, eng::kGroups[g]) != 0) continue;
        ImGui::PushID(c.name);
        bool v = c.on;
        if (ImGui::Checkbox(c.name, &v)) Toggle(c);
        ImGui::Indent(30 * S);
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(kDimV, "%s", c.hint);
        if (c.status == 2) ImGui::TextColored(ImVec4(1.0f, 0.47f, 0.39f, 1), "Trecho não encontrado nesta versão do jogo.");
        ImGui::PopTextWrapPos();
        ImGui::Unindent(30 * S);
        ImGui::Spacing();
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::End();
}

static void Draw() {
    if (g_compact) DrawCompact(); else DrawFull();
    DrawToast();
}

static double g_t0 = 0;
static void DrawBanner() {
    if (g_open || ImGui::GetTime() - g_t0 > 12.0) return;
    ImGui::SetNextWindowPos({20 * S, 20 * S});
    ImGui::Begin("##banner", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(kYellow, "JC3 MENU carregado. F8 ou / abre o menu.");
    ImGui::End();
}

// ───────────── janela, cursor e DirectX 11 ─────────────
static LRESULT CallOld(HWND w, UINT m, WPARAM wp, LPARAM lp) { return g_uni ? CallWindowProcW(oWndProc, w, m, wp, lp) : CallWindowProcA(oWndProc, w, m, wp, lp); }
static LRESULT CallDef(HWND w, UINT m, WPARAM wp, LPARAM lp) { return g_uni ? DefWindowProcW(w, m, wp, lp) : DefWindowProcA(w, m, wp, lp); }

typedef BOOL (WINAPI* SetCursorPosFn)(int, int);
typedef BOOL (WINAPI* ClipCursorFn)(const RECT*);
static SetCursorPosFn oSetCursorPos; static ClipCursorFn oClipCursor;
static BOOL WINAPI hkSetCursorPos(int x, int y) { if (g_open && !g_compact) return TRUE; return oSetCursorPos(x, y); }
static BOOL WINAPI hkClipCursor(const RECT* r) { if (g_open && !g_compact) return oClipCursor(nullptr); return oClipCursor(r); }

static LRESULT CALLBACK hkWndProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (g_open && !g_compact) {
        ImGui_ImplWin32_WndProcHandler(w, m, wp, lp);
        if (m == WM_SETCURSOR) return TRUE;
        if ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || (m >= WM_KEYFIRST && m <= WM_KEYLAST) || m == WM_INPUT) return CallDef(w, m, wp, lp);
    } else if (g_open && (m == WM_KEYDOWN || m == WM_KEYUP)) {
        if (wp >= VK_NUMPAD0 && wp <= VK_DECIMAL) return 0;   // o teclado numérico é só do menu
    }
    return CallOld(w, m, wp, lp);
}

// teclado lido direto do Windows: funciona mesmo se o jogo não repassar as teclas pela janela
static bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static void PollInput() {
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    const bool fg = pid == GetCurrentProcessId();
    static bool prev[5];
    const int ks[5] = {VK_F8, VK_OEM_2, 0xC1, VK_DIVIDE, VK_ESCAPE};
    for (int i = 0; i < 5; i++) {
        const bool dn = fg && Down(ks[i]), edge = dn && !prev[i]; prev[i] = dn;
        if (!edge) continue;
        if (i == 4) { if (g_open && !g_compact) g_open = false; continue; }
        const bool was = g_open; g_open = !g_open;
        if (g_open && !was) { g_compact = true; g_view = 0; }
        Log(g_open ? "Menu aberto (tecla %d)." : "Menu fechado (tecla %d).", ks[i]);
    }
    if (g_open && fg) {
        ImGuiIO& io = ImGui::GetIO();
        static const struct { int vk; ImGuiKey k; } map[] = {
            {VK_NUMPAD0, ImGuiKey_Keypad0}, {VK_NUMPAD2, ImGuiKey_Keypad2}, {VK_NUMPAD5, ImGuiKey_Keypad5}, {VK_NUMPAD8, ImGuiKey_Keypad8},
            {VK_DECIMAL, ImGuiKey_KeypadDecimal}, {VK_ADD, ImGuiKey_KeypadAdd}, {VK_RETURN, ImGuiKey_Enter}, {VK_TAB, ImGuiKey_Tab}};
        for (auto& m : map) io.AddKeyEvent(m.k, Down(m.vk));
        if (!g_compact) { io.AddMouseButtonEvent(0, Down(VK_LBUTTON)); io.AddMouseButtonEvent(1, Down(VK_RBUTTON)); }
    }
}

using PresentFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT);
using ResizeFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
static PresentFn oPresent; static ResizeFn oResize;
static ID3D11Device* g_dev; static ID3D11DeviceContext* g_ctx; static ID3D11RenderTargetView* g_rtv;

static void InitUi(IDXGISwapChain* sc) {
    g_dev->GetImmediateContext(&g_ctx);
    DXGI_SWAP_CHAIN_DESC d; sc->GetDesc(&d);
    g_hwnd = d.OutputWindow;
    S = std::max(0.8f, d.BufferDesc.Height / 1080.0f);
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr;
    static const ImWchar gl[] = {0x20, 0xFF, 0x2022, 0x2022, 0x2026, 0x2026, 0x2190, 0x2193, 0};
    const bool bah = GetFileAttributesA("C:\\Windows\\Fonts\\bahnschrift.ttf") != INVALID_FILE_ATTRIBUTES;
    const char* f1 = bah ? "C:\\Windows\\Fonts\\bahnschrift.ttf" : "C:\\Windows\\Fonts\\segoeui.ttf";
    if (GetFileAttributesA(f1) != INVALID_FILE_ATTRIBUTES) {
        io.Fonts->AddFontFromFileTTF(f1, 19 * S, nullptr, gl);
        g_big = io.Fonts->AddFontFromFileTTF(bah ? f1 : "C:\\Windows\\Fonts\\segoeuib.ttf", 30 * S, nullptr, gl);
    }
    Theme();
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);
    g_uni = IsWindowUnicode(g_hwnd) != 0;
    oWndProc = (WNDPROC)(g_uni ? SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)hkWndProc) : SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, (LONG_PTR)hkWndProc));
    g_ready = true; g_t0 = ImGui::GetTime();
    Log("UI iniciada. janela=%p unicode=%d altura=%u escala=%.2f", (void*)g_hwnd, (int)g_uni, d.BufferDesc.Height, S);
}

static HRESULT WINAPI hkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    static bool first = true;
    if (first) { first = false; Log("Primeiro Present recebido."); }
    if (!g_ready && SUCCEEDED(sc->GetDevice(__uuidof(ID3D11Device), (void**)&g_dev))) InitUi(sc);
    if (g_ready) {
        if (!g_rtv) {
            ID3D11Texture2D* bb = nullptr;
            if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb))) { g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv); bb->Release(); }
        }
        PollInput();
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame();
        ImGui::GetIO().MouseDrawCursor = false;
        {   // modo expandido: cursor do Windows sempre visível e solto
            static bool prevExp = false; static int added = 0;
            const bool exp = g_open && !g_compact;
            if (exp != prevExp) {
                prevExp = exp;
                if (exp) { int c = ShowCursor(TRUE); added++; while (c < 0 && added < 20) { c = ShowCursor(TRUE); added++; } }
                else { while (added > 0) { ShowCursor(FALSE); added--; } }
                Log(exp ? "Cursor liberado (modo expandido)." : "Cursor devolvido ao jogo.");
            }
            if (exp) { ClipCursor(nullptr); SetCursor(LoadCursor(nullptr, ImGui::GetIO().WantTextInput ? IDC_IBEAM : IDC_ARROW)); }
        }
        ImGui::NewFrame();
        if (g_open) Draw(); else { DrawToast(); DrawBanner(); }
        ImGui::Render();
        if (g_rtv) {
            ID3D11RenderTargetView* old = nullptr; ID3D11DepthStencilView* ds = nullptr;
            g_ctx->OMGetRenderTargets(1, &old, &ds);
            g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            g_ctx->OMSetRenderTargets(1, &old, ds);
            if (old) old->Release();
            if (ds) ds->Release();
        }
    }
    return oPresent(sc, sync, flags);
}

static HRESULT WINAPI hkResize(IDXGISwapChain* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) {
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
    return oResize(sc, n, w, h, f, fl);
}

static DWORD WINAPI HookThread(LPVOID) {
    for (int tent = 1; tent <= 15; tent++) {
        Sleep(2500);
        Log("Tentativa %d: criando dispositivo DX11 temporário...", tent);
        HWND w = CreateWindowExA(0, "STATIC", "", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, 0, 0, 0, 0);
        DXGI_SWAP_CHAIN_DESC d = {};
        d.BufferCount = 1; d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.OutputWindow = w; d.SampleDesc.Count = 1; d.Windowed = TRUE;
        IDXGISwapChain* sc = nullptr; ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr;
        const HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, &sc, &dev, nullptr, &ctx);
        if (FAILED(hr)) { Log("CreateDevice falhou (0x%08lX).", (unsigned long)hr); DestroyWindow(w); continue; }
        void** vt = *reinterpret_cast<void***>(sc);
        void* present = vt[8]; void* resize = vt[13];
        sc->Release(); dev->Release(); ctx->Release(); DestroyWindow(w);
        MH_STATUS a = MH_Initialize();
        MH_STATUS b = MH_CreateHook(present, (void*)&hkPresent, (void**)&oPresent);
        MH_STATUS c = MH_CreateHook(resize, (void*)&hkResize, (void**)&oResize);
        MH_STATUS e = MH_EnableHook(present), f = MH_EnableHook(resize);
        LPVOID t1 = nullptr, t2 = nullptr;
        MH_STATUS u1 = MH_CreateHookApiEx(L"user32", "SetCursorPos", (LPVOID)&hkSetCursorPos, (LPVOID*)&oSetCursorPos, &t1);
        MH_STATUS u2 = MH_CreateHookApiEx(L"user32", "ClipCursor", (LPVOID)&hkClipCursor, (LPVOID*)&oClipCursor, &t2);
        if (u1 == MH_OK) MH_EnableHook(t1);
        if (u2 == MH_OK) MH_EnableHook(t2);
        Log("MinHook: init=%d present=%d resize=%d ativar=%d/%d | cursor: %d/%d (0 = ok).", (int)a, (int)b, (int)c, (int)e, (int)f, (int)u1, (int)u2);
        Log("Ganchos prontos. Aguardando o jogo desenhar um quadro...");
        return 0;
    }
    Log("ERRO: desisti depois de 15 tentativas.");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE mod, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(mod);
    GetModuleFileNameA(mod, g_logPath, MAX_PATH);
    strcat(g_logPath, ".log");
    remove(g_logPath);
    Log("JC3 Menu carregado.");
    CloseHandle(CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr));
    return TRUE;
}
