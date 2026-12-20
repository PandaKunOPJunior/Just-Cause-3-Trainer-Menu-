// Motor de remendos do menu do Just Cause 3 (64 bits): busca por padrão de bytes (AOB), remendos e pequenos desvios.
// Os padrões e as alterações vêm das tabelas do Cheat Engine enviadas pelo usuário.
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace eng {

static std::map<std::string, uintptr_t> g_cache;

static void ModuleRange(uintptr_t& b, size_t& n) {
    b = (uintptr_t)GetModuleHandleW(nullptr);
    auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    n = nt->OptionalHeader.SizeOfImage;
}
// primeiro trecho de código do executável que casa com o padrão ("??" = qualquer byte); 0 se não achar
static uintptr_t Scan(const char* pat) {
    auto hit = g_cache.find(pat);
    if (hit != g_cache.end() && hit->second) return hit->second;
    std::vector<int> p;
    for (const char* s = pat; *s;) {
        while (*s == ' ') s++;
        if (!*s) break;
        if (*s == '?') { p.push_back(-1); while (*s && *s != ' ') s++; }
        else { p.push_back((int)strtol(s, nullptr, 16)); while (*s && *s != ' ') s++; }
    }
    uintptr_t found = 0, b; size_t n; ModuleRange(b, n);
    for (uintptr_t a = b; a < b + n && !found;) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t end = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        const bool code = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                          (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
        if (code && end - a >= p.size()) {
            auto m = (const uint8_t*)a;
            for (size_t i = 0, last = end - a - p.size(); i <= last; i++) {
                size_t k = 0;
                while (k < p.size() && (p[k] < 0 || m[i + k] == p[k])) k++;
                if (k == p.size()) { found = a + i; break; }
            }
        }
        a = end;
    }
    if (found) g_cache[pat] = found;
    return found;
}

static bool WriteBytes(uintptr_t a, const uint8_t* d, size_t n) {
    DWORD old;
    if (!VirtualProtect((void*)a, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy((void*)a, d, n);
    VirtualProtect((void*)a, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)a, n);
    return true;
}

// ── emissor de código x64 ──
struct Em {
    uintptr_t base = 0, ret = 0; std::vector<uint8_t> v;
    uintptr_t here() const { return base + v.size(); }
    void raw(std::initializer_list<int> b) { for (int x : b) v.push_back((uint8_t)x); }
    void bytes(const uint8_t* p, size_t n) { v.insert(v.end(), p, p + n); }
    void imm32(uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((x >> (8 * i)) & 0xFF); }
    void disp(uintptr_t t, int trailing = 0) { imm32((uint32_t)(int32_t)((intptr_t)t - (intptr_t)(here() + 4 + trailing))); }
    void store(int reg, uintptr_t slot) {   // mov [rip+slot], reg64
        v.push_back((uint8_t)(0x48 | (reg >= 8 ? 4 : 0))); v.push_back(0x89); v.push_back((uint8_t)(((reg & 7) << 3) | 5)); disp(slot);
    }
    void jmpRet() { raw({0xE9}); imm32((uint32_t)(int32_t)((intptr_t)ret - (intptr_t)(here() + 4))); }
};

static uint8_t* g_blk = nullptr; static size_t g_codeOff = 0x100;
static uint8_t* AllocNear() {
    uintptr_t b; size_t n; ModuleRange(b, n);
    for (uintptr_t off = 0x10000; off < 0x70000000; off += 0x10000) {
        const uintptr_t t[2] = {b + n + off, b > off ? b - off : 0};
        for (uintptr_t a : t) {
            if (!a) continue;
            void* p = VirtualAlloc((void*)a, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p) return (uint8_t*)p;
        }
    }
    return nullptr;
}
static bool EnsureBlock() { if (!g_blk) g_blk = AllocNear(); return g_blk != nullptr; }
static uintptr_t Slot(int i) { return (uintptr_t)g_blk + 8 * i; }   // espaços de dados: 0 = ponteiro do jogador

struct Saved { uintptr_t addr; std::vector<uint8_t> orig; };
struct Patch { const char* pat; int off; std::vector<uint8_t> bytes; };
struct Hook { const char* pat; int len; std::function<void(Em&)> pre; };

static bool InstallHook(const Hook& h, std::vector<Saved>& saved) {
    const uintptr_t at = Scan(h.pat);
    if (!at || !EnsureBlock()) return false;
    Saved sv{at, std::vector<uint8_t>(h.len)};
    memcpy(sv.orig.data(), (void*)at, h.len);
    g_codeOff = (g_codeOff + 15) & ~(size_t)15;
    const uintptr_t cave = (uintptr_t)g_blk + g_codeOff;
    Em e; e.base = cave; e.ret = at + h.len;
    h.pre(e);
    e.bytes(sv.orig.data(), h.len);
    e.jmpRet();
    if (g_codeOff + e.v.size() > 0xF000) return false;
    memcpy((void*)cave, e.v.data(), e.v.size());
    g_codeOff += e.v.size();
    uint8_t j[16]; memset(j, 0x90, sizeof j);
    j[0] = 0xE9; *(int32_t*)(j + 1) = (int32_t)((intptr_t)cave - (intptr_t)(at + 5));
    if (!WriteBytes(at, j, h.len)) return false;
    saved.push_back(sv);
    return true;
}

struct Cheat {
    const char* group; const char* name; const char* hint;
    std::vector<Patch> patches; std::vector<Hook> hooks; bool needPlayer;
    bool on = false; int status = 0;   // status: 0 ainda não testado, 1 ok, 2 trecho não encontrado
    std::vector<Saved> saved;
};

// ponteiro do jogador (vem do script "Activate Player Scripts" da tabela): fica instalado depois de pedido
static std::vector<Saved> g_playerSaved; static bool g_playerOk = false;
static bool EnsurePlayer() {
    if (g_playerOk) return true;
    if (!EnsureBlock()) return false;
    Hook h{"4C 89 41 04 44 89 41 0C 66 0F 6E C8", 8, [](Em& e) { e.store(2, Slot(0)); }};   // mov [jogador], rdx
    g_playerOk = InstallHook(h, g_playerSaved);
    return g_playerOk;
}

static bool Enable(Cheat& c) {
    if (c.on) return true;
    std::vector<Saved> done;
    bool ok = true;
    if (c.needPlayer && !EnsurePlayer()) ok = false;
    for (auto& p : c.patches) {
        if (!ok) break;
        const uintptr_t at = Scan(p.pat);
        if (!at) { ok = false; break; }
        Saved sv{at + p.off, std::vector<uint8_t>(p.bytes.size())};
        memcpy(sv.orig.data(), (void*)(at + p.off), p.bytes.size());
        if (!WriteBytes(at + p.off, p.bytes.data(), p.bytes.size())) { ok = false; break; }
        done.push_back(sv);
    }
    for (auto& h : c.hooks) { if (!ok) break; if (!InstallHook(h, done)) ok = false; }
    if (!ok) {   // desfaz o que já foi aplicado
        for (auto it = done.rbegin(); it != done.rend(); ++it) WriteBytes(it->addr, it->orig.data(), it->orig.size());
        c.status = 2; return false;
    }
    c.saved = done; c.on = true; c.status = 1;
    return true;
}
static void Disable(Cheat& c) {
    if (!c.on) return;
    for (auto it = c.saved.rbegin(); it != c.saved.rend(); ++it) WriteBytes(it->addr, it->orig.data(), it->orig.size());
    c.saved.clear(); c.on = false;
}

static std::vector<uint8_t> Nops(int n) { return std::vector<uint8_t>(n, 0x90); }

static std::vector<Cheat>& Cheats() {
    static std::vector<Cheat> v;
    if (!v.empty()) return v;
    auto add = [&](Cheat c) { v.push_back(std::move(c)); };
    // ── Jogador ──
    add({"Jogador", "Vida infinita", "O dano deixa de afetar o Rico. Vale depois que o jogo atualiza o personagem (ande ou pule uma vez).",
         {}, {{"66 29 EA 48 89 F9", 6, [](Em& e) {
              e.raw({0x48, 0x3B, 0x3D}); e.disp(Slot(0));   // cmp rdi,[jogador]
              e.raw({0x75, 0x08});                          // jne +8
              e.raw({0x48, 0x89, 0xF9}); e.jmpRet(); }}}, true});
    add({"Jogador", "Pontos de desafio 99999", "Os desafios passam a render a pontuação máxima.",
         {}, {{"49 8B 4F 18 4C 39 E1", 7, [](Em& e) { e.raw({0x41, 0xC7, 0x47, 0x18, 0x9F, 0x86, 0x01, 0x00}); }}}, false});
    // ── Armas ──
    add({"Armas", "Munição infinita", "A munição e as granadas não diminuem.", {{"41 39 E8 41 0F 4C E8", 3, Nops(4)}}, {}, false});
    add({"Armas", "Sem recarregar", "Dispara sem precisar recarregar (não serve para lança-foguetes).", {{"44 29 C0 4C 8B 01", 0, Nops(3)}}, {}, false});
    add({"Armas", "Sem recuo", "A arma não sobe ao atirar.", {{"F3 0F 11 8F 68 02 00 00 0F 28 C7", 0, Nops(8)}}, {}, false});
    add({"Armas", "Sem dispersão", "Os tiros vão todos no mesmo ponto.",
         {{"F3 0F 11 87 6C 02 00 00 F3 0F 58 BF 78 02 00 00", 0, Nops(8)}, {"F3 0F 11 87 6C 02 00 00 F3 0F 58 BF 78 02 00 00", 0x10, Nops(8)}}, {}, false});
    // ── Veículos ──
    add({"Veículos", "Nitro infinito", "O nitro dos veículos não acaba.", {{"F3 0F 11 83 C8 4C 00 00", 0, Nops(8)}}, {}, false});
    // ── Wingsuit ──
    add({"Wingsuit", "Turbo infinito", "O impulso do wingsuit não acaba.", {{"F3 0F 11 83 94 2F 00 00 76", 0, Nops(8)}}, {}, false});
    add({"Wingsuit", "Pontuação máxima (44444)", "Os percursos de wingsuit dão 44444 pontos.",
         {{"F3 0F 58 B3 78 02 00 00", 0, {0xC7, 0x83, 0x78, 0x02, 0x00, 0x00, 0x00, 0x9C, 0x2D, 0x47, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90}}}, {}, false});
    // ── Desafios e cronômetros ──
    add({"Desafios", "Congelar cronômetros", "Os relógios dos desafios param.", {{"89 8B C8 00 00 00 48 8B", 0, {0x8B, 0x8B, 0xC8, 0x00, 0x00, 0x00}}}, {}, false});
    add({"Desafios", "Congelar tiro ao alvo", "O relógio das provas de tiro para.", {{"F3 0F 5C F7 48 89 D9", 0, Nops(4)}}, {}, false});
    add({"Desafios", "Congelar demolição", "O relógio das provas de demolição para.", {{"F3 41 0F 11 85 5C 02 00 00 41 0F 2E B5 5C 02 00 00", 0, Nops(9)}}, {}, false});
    add({"Desafios", "Combo de demolição não cai", "O combo da demolição nunca se perde.", {{"F3 41 0F 11 85 6C 02 00 00 0F 2F C6", 0, Nops(9)}}, {}, false});
    add({"Desafios", "Congelar tempo do telhado", "O relógio da prova do telhado para.", {{"F3 0F 58 43 4C F3 0F 11", 0, Nops(5)}}, {}, false});
    // ── Equipamento ──
    add({"Equipamento", "Desbloquear todos os mods", "Libera todos os mods de equipamento (ligue de novo ao recarregar o save).",
         {}, {{"48 8B 06 80 78 15 00 74", 7, [](Em& e) { e.raw({0x48, 0x8B, 0x06, 0xC6, 0x40, 0x15, 0x01, 0xC6, 0x40, 0x14, 0x01}); }}}, false});
    return v;
}
static const char* const kGroups[6] = {"Jogador", "Armas", "Veículos", "Wingsuit", "Desafios", "Equipamento"};
static int GroupCount(int g, int* active = nullptr) {
    int n = 0, a = 0;
    for (auto& c : Cheats()) if (!strcmp(c.group, kGroups[g])) { n++; a += c.on; }
    if (active) *active = a;
    return n;
}
static void DisableAll() { for (auto& c : Cheats()) Disable(c); }

}  // namespace eng
