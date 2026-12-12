#include "Scaling.hpp"
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

namespace GOTHIC_NAMESPACE {
namespace {
    using ManaScaling::Settings;
    std::wstring SystemFile(const wchar_t* name) {
        wchar_t path[32768]{};
        DWORD n = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(sizeof(path)/sizeof(path[0])));
        if (!n || n >= sizeof(path)/sizeof(path[0])) return {};
        std::wstring result(path, n);
        auto p = result.find_last_of(L"\\/");
        if (p == std::wstring::npos) return {};
        result.resize(p + 1);
        return result + name;
    }
    const Settings& Config() {
        static const Settings s = [] {
            Settings value;
            const auto path = SystemFile(L"Gothic.ini");
            if (path.empty()) return value;
            constexpr const wchar_t* section = L"MANA_SCALING";
            value.enabled = GetPrivateProfileIntW(section, L"Enabled", 1, path.c_str()) != 0;
            value.debug = GetPrivateProfileIntW(section, L"DebugLog", 1, path.c_str()) != 0;
            const unsigned base = GetPrivateProfileIntW(section, L"BaseMana", 10, path.c_str());
            if (base <= 100000) value.baseMana = static_cast<int>(base);
            wchar_t buf[64]{};
            GetPrivateProfileStringW(section, L"DamagePercentPerMana", L"1.0", buf, 64, path.c_str());
            wchar_t* end = nullptr;
            double p = std::wcstod(buf, &end);
            if (end != buf && *end == L'\0' && std::isfinite(p) && p >= 0.0 && p <= 100.0) value.percent = p;
            return value;
        }();
        return s;
    }
    void AppendLog(const wchar_t* path, const char* line) {
        if (!path || !*path) return;
        HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return;
        DWORD wrote = 0;
        WriteFile(f, line, static_cast<DWORD>(std::strlen(line)), &wrote, nullptr);
        CloseHandle(f);
    }
    void Log(const char* line) {
        if (!Config().debug) return;
        // TEMP is writable even if System is protected or virtualized by the launcher.
        wchar_t temp[32768]{};
        DWORD n = GetTempPathW(static_cast<DWORD>(sizeof(temp)/sizeof(temp[0])), temp);
        if (n > 0 && n < sizeof(temp)/sizeof(temp[0]) - 32) {
            lstrcatW(temp, L"ManaScaling.log");
            AppendLog(temp, line);
        }
        const auto systemPath = SystemFile(L"ManaScaling.log");
        AppendLog(systemPath.c_str(), line);
        OutputDebugStringA(line);
    }
    // Runs during module initialization, even on an unsupported engine.
    const bool diagnosticStarted = [] {
        char line[256];
        const auto& c = Config();
        std::snprintf(line, sizeof(line), "[ManaScaling 0.1.1] startup pid=%lu engine=%d enabled=%d percent=%.3f baseMana=%d\r\n",
                      static_cast<unsigned long>(GetCurrentProcessId()), GetGameVersion(), c.enabled ? 1 : 0, c.percent, c.baseMana);
        Log(line);
        return true;
    }();
    struct CastContext {
        oCSpell* spell;
        oCVisualFX* initialEffect;
        int mana;
        double multiplier;
        bool applied = false;
    };
    // A cast can invoke another cast. Always restore the outer scope.
    // ZenGin spell processing occurs on the game thread. No PE TLS is needed.
    CastContext* activeCast = nullptr;
    struct CastScope {
        CastContext* previous;
        explicit CastScope(CastContext* next) noexcept : previous(activeCast) { activeCast = next; }
        ~CastScope() { activeCast = previous; }
    };
    void ScaleEffect(oCVisualFX* fx) {
        auto* ctx = activeCast;
        if (!ctx || !fx || ctx->applied) return;
        // Identity, not the hero's currently selected item at impact time.
        if (fx != ctx->initialEffect && fx != ctx->spell->effect) {
            Log("FX ignored: not the spell's primary effect\r\n");
            return;
        }
        const float base = fx->GetDamage();
        char fxLine[160];
        std::snprintf(fxLine, sizeof(fxLine), "Primary visual effect damage=%.2f multiplier=%.3f\r\n", base, ctx->multiplier);
        Log(fxLine);
        const float scaled = ManaScaling::Damage(base, ctx->multiplier);
        if (!(scaled > base)) return;
        ctx->applied = true; // guards multi-target FX calling base/child Cast
        fx->SetDamage(scaled); // virtual dispatch propagates to multi-target effects
        char line[256];
        std::snprintf(line, sizeof(line), "rune spell=%d mana=%d x%.3f damage=%.2f -> %.2f\r\n",
                      ctx->spell->spellID, ctx->mana, ctx->multiplier, base, scaled);
        Log(line);
    }
}

// Verified Gothic II Addon 2.6 engine addresses from Gothic API.
// This file is compiled exclusively for G2A; the template's HOOKSPACE checks the engine.
int __fastcall SpellCast(oCSpell* self, void*);
void __fastcall VisualCast(oCVisualFX* self, void*, int arg);
void __fastcall MultiCast(oCVisFX_MultiTarget* self, void*, int arg);
auto HookSpellCast = ::Union::CreateHook(reinterpret_cast<void*>(0x00485360), &SpellCast, ::Union::HookType::Hook_Detours);
auto HookVisualCast = ::Union::CreateHook(reinterpret_cast<void*>(0x00493160), &VisualCast, ::Union::HookType::Hook_Detours);
auto HookMultiCast = ::Union::CreateHook(reinterpret_cast<void*>(0x0049F260), &MultiCast, ::Union::HookType::Hook_Detours);
namespace {
    const bool diagnosticHooksConstructed = [] { Log("Hook objects constructed\r\n"); return true; }();
}


int __fastcall SpellCast(oCSpell* self, void* edx) {
    // Suppress inheritance of an outer cast when spell logic invokes a nested cast.
    CastScope clear(nullptr);
    const auto& conf = Config();
    if (!conf.enabled || !self || !oCNpc::player || self->spellCasterNpc != oCNpc::player)
        return HookSpellCast(self, edx);
    char castLine[240];
    const int mana = self->spellCasterNpc->GetAttribute(NPC_ATR_MANAMAX);
    std::snprintf(castLine, sizeof(castLine), "Hero Cast spell=%d maxMana=%d damagePerLevel=%d effect=%p\r\n",
                  self->spellID, mana, self->damagePerLevel, static_cast<void*>(self->effect));
    Log(castLine);
    auto* book = self->spellCasterNpc->GetSpellBook();
    auto* item = book ? book->GetSpellItem(self) : nullptr;
    // Gothic II uses the same item category for runes AND scrolls; scrolls are stackable.
    if (!item) {
        Log("Hero Cast: spellbook did not return an item\r\n");
        return HookSpellCast(self, edx);
    }
    std::snprintf(castLine, sizeof(castLine), "Item mainflag=0x%08X flags=0x%08X\r\n",
                  static_cast<unsigned>(item->mainflag), static_cast<unsigned>(item->flags));
    Log(castLine);
    if (!ManaScaling::IsRune((item->mainflag & ITM_CAT_RUNE) != 0,
                             (item->flags & ITM_FLAG_MULTI) != 0)) {
        Log("Hero Cast: scroll or other non-rune item, unchanged\r\n");
        return HookSpellCast(self, edx);
    }
    const double factor = ManaScaling::Multiplier(mana, conf);
    if (factor <= 1.0) return HookSpellCast(self, edx);
    CastContext context{self, self->effect, mana, factor};
    CastScope scope(&context);
    const int spellId = self->spellID;
    int result = HookSpellCast(self, edx);
    if (!context.applied) {
        char line[192];
        std::snprintf(line, sizeof(line), "rune spell=%d mana=%d x%.3f no positive primary FX damage intercepted\r\n", spellId, mana, factor);
        Log(line);
    }
    return result;
}
void __fastcall VisualCast(oCVisualFX* self, void* edx, int arg) {
    ScaleEffect(self);
    HookVisualCast(self, edx, arg);
}
void __fastcall MultiCast(oCVisFX_MultiTarget* self, void* edx, int arg) {
    ScaleEffect(self);
    HookMultiCast(self, edx, arg);
}
}
