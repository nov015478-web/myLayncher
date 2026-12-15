// =====================================================================
//  WithstandZ  |  нативный порт GameGuardian-скрипта WithstandZ_v6-15.lua
//  arm64-v8a, Unity IL2CPP, офлайн-режим.
//
//  Как это работает (то же, что делал Lua, только без пещер в сыром коде):
//    * "хуки с пещерой"  -> Dobby + маленькая naked-заглушка: вызывает C++ pre-функцию
//                           с this и дальше прыгает в оригинал (регистры/стек не трогаются);
//    * "RET-патчи"       -> запись одной инструкции RET в начало метода (зомби, голод, отдача);
//    * "охранники урона" -> naked-заглушка: this == игрок -> RET, иначе в оригинал;
//    * меню              -> ImGui поверх eglSwapBuffers, ввод через nativeInjectEvent.
//  il2cpp-API не нужен: всё по оффсетам libil2cpp.so (как в скрипте).
// =====================================================================
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <jni.h>
#include <android/input.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include "backends/imgui_impl_opengl3.h"
#include "imgui.h"

#include "dobby.h"
#include "log.h"

#define HID __attribute__((visibility("hidden")))

// ---------------------------------------------------------------------
//  Оффсеты (libil2cpp.so) — из WithstandZ_v6-15.lua
// ---------------------------------------------------------------------
namespace OFF
{
    constexpr uintptr_t get_AmmoHave = 0x138413c;  // только для проверки версии
    constexpr uintptr_t FPSUpdate    = 0x1362a80;  // FPSController.Update
    constexpr uintptr_t opImplicit   = 0x13a31a8;  // ProtectedInt.op_Implicit(Int32)
    constexpr uintptr_t Shoot        = 0x1384758;
    constexpr uintptr_t dmgApply     = 0x1360d34;  // DamageManager.ApplyDamage
    constexpr uintptr_t dmgapply     = 0x1369904;  // DamageManager.applyDamage
    constexpr uintptr_t dmgDirect    = 0x1369a50;  // DamageManager.DirectDamage (необязательный)
    constexpr uintptr_t dmgRPC       = 0x1369a6c;  // DamageManager.DirectDamageRPC
    constexpr uintptr_t DayUpdate    = 0x1367f48;  // DayNightCycle.Update
    constexpr uintptr_t CraftUpdate  = 0x137e5a0;  // ItemCrafterManager.Update
    constexpr uintptr_t CoinUpdate   = 0x137e0ac;  // ItemCrafterCoinManager.Update
    constexpr uintptr_t InvUpdate    = 0x1358bcc;  // CharacterInventory.Update
    constexpr uintptr_t AddByIndex   = 0x1350cfc;  // CharacterInventory.AddItemByIndex(int index, int num, int numtag)
}

// ---------------------------------------------------------------------
//  Состояние / настройки
// ---------------------------------------------------------------------
struct Config
{
    bool ammo = false, zombie = false, needs = false, god = false, stamina = false;
    bool spread = false, recoil = false, autoFire = false, dmg = false, pen = false, dist = false;
    bool spdc = false, spdm = false, fovt = false, fovg = false, rate = false, freeze = false;
    bool craftFast = false, infInv = false;
    float speed = 1.4f;      // множители к исходным значениям игры
    float fov = 1.15f;
    float fireRate = 0.05f;  // пауза между выстрелами, сек
    int damage = 9999;       // урон оружия
    int penetrate = 10;      // сколько целей пробивает
    float distance = 500.0f; // дальность
};
static Config C;

static uintptr_t g_base = 0;                  // база libil2cpp.so
static std::atomic<bool> g_baseOk{false};
static std::atomic<bool> g_hooksDone{false};
static int g_hooksOk = 0, g_hooksTotal = 0;
static std::string g_hooksFailed;

static inline uintptr_t Addr(uintptr_t off) { return g_base + off; }
static inline uintptr_t Untag(uintptr_t p) { return p & 0x00FFFFFFFFFFFFFFull; }
static inline bool Plausible(uintptr_t p) { return p > 0x10000; }

// ---------------------------------------------------------------------
//  Безопасное чтение памяти (аналог gg.getValues: не падает на мусорных указателях)
//  Пишем из чужой памяти в pipe: ядро вернёт EFAULT, а не уроним процесс.
// ---------------------------------------------------------------------
static std::mutex g_pipeMx;
static int g_pipe[2] = {-1, -1};

static bool SafeRead(uintptr_t addr, void* dst, size_t n)
{
    addr = Untag(addr);
    if (!Plausible(addr) || n == 0)
        return false;

    std::lock_guard<std::mutex> lk(g_pipeMx);
    if (g_pipe[0] < 0)
    {
        if (pipe2(g_pipe, O_NONBLOCK | O_CLOEXEC) != 0)
        {
            g_pipe[0] = g_pipe[1] = -1;
            return false;
        }
    }

    uint8_t* out = (uint8_t*)dst;
    while (n)
    {
        size_t chunk = n > 4096 ? 4096 : n;
        ssize_t w = write(g_pipe[1], (const void*)addr, chunk);
        if (w <= 0)
            return false;

        size_t got = 0;
        while (got < (size_t)w)
        {
            ssize_t r = read(g_pipe[0], out + got, (size_t)w - got);
            if (r <= 0)
                return false;
            got += (size_t)r;
        }
        if ((size_t)w != chunk)
            return false;

        addr += chunk; out += chunk; n -= chunk;
    }
    return true;
}

static bool Rd32(uintptr_t a, uint32_t& v) { return SafeRead(a, &v, 4); }
static bool RdPtr(uintptr_t a, uintptr_t& v)
{
    uint64_t t = 0;
    if (!SafeRead(a, &t, 8)) return false;
    v = Untag((uintptr_t)t);
    return true;
}

// массив il2cpp: длина на +0x18, элементы с +0x20
static bool ReadArray(uintptr_t arr, uint32_t maxn, std::vector<uintptr_t>& out)
{
    out.clear();
    uint32_t n = 0;
    if (!Plausible(Untag(arr)) || !Rd32(arr + 0x18, n) || n < 1 || n > maxn)
        return false;

    std::vector<uint64_t> raw(n);
    if (!SafeRead(arr + 0x20, raw.data(), (size_t)n * 8))
        return false;

    for (uint64_t p : raw)
    {
        uintptr_t u = Untag((uintptr_t)p);
        if (Plausible(u)) out.push_back(u);
    }
    return true;
}

// ---------------------------------------------------------------------
//  Запись кода (RET-патчи)
// ---------------------------------------------------------------------
static constexpr uint32_t ARM64_RET = 0xD65F03C0;

static bool WriteCode(uintptr_t a, const void* data, size_t n)
{
    long ps = sysconf(_SC_PAGESIZE);
    uintptr_t p0 = a & ~(uintptr_t)(ps - 1);
    size_t len = ((a + n + ps - 1) & ~(uintptr_t)(ps - 1)) - p0;

    if (mprotect((void*)p0, len, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
        return false;

    memcpy((void*)a, data, n);
    __builtin___clear_cache((char*)a, (char*)(a + n));
    mprotect((void*)p0, len, PROT_READ | PROT_EXEC);
    return true;
}

struct RetPatch
{
    const char* name;
    uintptr_t off;
    uint32_t orig;
    bool on;
};

static void SetRet(RetPatch& p, bool enable)
{
    if (!g_baseOk) return;
    uintptr_t a = Addr(p.off);

    if (enable && !p.on)
    {
        uint32_t cur = *(volatile uint32_t*)a;
        if (cur == ARM64_RET) return;          // уже RET, оригинал неизвестен — не трогаем
        p.orig = cur;
        if (WriteCode(a, &ARM64_RET, 4)) p.on = true;
    }
    else if (!enable && p.on)
    {
        if (WriteCode(a, &p.orig, 4)) p.on = false;
    }
}

// зомби не атакуют и стоят на месте
static RetPatch ZOMBIE[] = {
    {"AICharacterController.Attack",      0x1345ccc, 0, false},
    {"NewAIZombie.Attack",                0x1349c4c, 0, false},
    {"ZombieNetworkAI.Attack",            0x13937fc, 0, false},
    {"AnimalCharacter.DoAttack",          0x1364754, 0, false},
    {"AICharacterController.FixedUpdate", 0x1345f30, 0, false},
    {"NewAIZombie.Update",                0x1349e88, 0, false},
    {"ZombieNetworkAI.Update",            0x1392314, 0, false},
    {"MassiveAIController.Update",        0x1348a3c, 0, false},
};
// голод / жажда / вирус не растут
static RetPatch NEEDS[] = {
    {"hungryUpdate",    0x136121c, 0, false},
    {"thirstilyUpdate", 0x136138c, 0, false},
    {"virusUpdate",     0x1361500, 0, false},
};
// без отдачи (вместе с KickPower = 0 в Shoot)
static RetPatch KICK[] = {
    {"FPSController.Kick", 0x1362584, 0, false},
};

template <size_t N> static void SetRetGroup(RetPatch (&arr)[N], bool enable)
{
    for (auto& p : arr) SetRet(p, enable);
}

// =====================================================================
//  Хуки: naked-заглушки
// =====================================================================
// pre-хук: сохраняет x0-x8 и d0-d7, зовёт PRE(this), восстанавливает и прыгает в оригинал.
// Стек и остальные регистры не трогаются -> подходит для методов с любой сигнатурой.
#define DEFINE_PREHOOK(NAME, PRE)                                                          \
    extern "C" { HID void* g_orig_##NAME = nullptr; }                                      \
    extern "C" HID __attribute__((naked, noinline)) void stub_##NAME()                     \
    {                                                                                      \
        asm volatile(                                                                      \
            "stp x29, x30, [sp, #-160]!\n"                                                 \
            "mov x29, sp\n"                                                                \
            "stp x0, x1, [sp, #16]\n"                                                      \
            "stp x2, x3, [sp, #32]\n"                                                      \
            "stp x4, x5, [sp, #48]\n"                                                      \
            "stp x6, x7, [sp, #64]\n"                                                      \
            "stp d0, d1, [sp, #80]\n"                                                      \
            "stp d2, d3, [sp, #96]\n"                                                      \
            "stp d4, d5, [sp, #112]\n"                                                     \
            "stp d6, d7, [sp, #128]\n"                                                     \
            "str x8, [sp, #144]\n"                                                         \
            "bl " #PRE "\n"                                                                \
            "ldr x8, [sp, #144]\n"                                                         \
            "ldp d6, d7, [sp, #128]\n"                                                     \
            "ldp d4, d5, [sp, #112]\n"                                                     \
            "ldp d2, d3, [sp, #96]\n"                                                      \
            "ldp d0, d1, [sp, #80]\n"                                                      \
            "ldp x6, x7, [sp, #64]\n"                                                      \
            "ldp x4, x5, [sp, #48]\n"                                                      \
            "ldp x2, x3, [sp, #32]\n"                                                      \
            "ldp x0, x1, [sp, #16]\n"                                                      \
            "ldp x29, x30, [sp], #160\n"                                                   \
            "adrp x16, g_orig_" #NAME "\n"                                                 \
            "ldr x16, [x16, :lo12:g_orig_" #NAME "]\n"                                     \
            "br x16\n");                                                                   \
    }

// охранник урона: если включён god и this == игрок -> сразу RET, иначе оригинал
extern "C" { HID uint32_t g_guardOn = 0; HID uintptr_t g_player = 0; }

#define DEFINE_GUARD(NAME)                                                                 \
    extern "C" { HID void* g_orig_##NAME = nullptr; }                                      \
    extern "C" HID __attribute__((naked, noinline)) void stub_##NAME()                     \
    {                                                                                      \
        asm volatile(                                                                      \
            "adrp x16, g_guardOn\n"                                                        \
            "ldr w16, [x16, :lo12:g_guardOn]\n"                                            \
            "cbz w16, 1f\n"                                                                \
            "adrp x16, g_player\n"                                                         \
            "ldr x16, [x16, :lo12:g_player]\n"                                             \
            "cbz x16, 1f\n"                                                                \
            "cmp x0, x16\n"                                                                \
            "b.ne 1f\n"                                                                    \
            "ret\n"                                                                        \
            "1:\n"                                                                         \
            "adrp x16, g_orig_" #NAME "\n"                                                 \
            "ldr x16, [x16, :lo12:g_orig_" #NAME "]\n"                                     \
            "br x16\n");                                                                   \
    }

extern "C" HID void pre_Shoot(void* self);
extern "C" HID void pre_FPSUpdate(void* self);
extern "C" HID void pre_DayUpdate(void* self);
extern "C" HID void pre_InvUpdate(void* self);
extern "C" HID void pre_CraftUpdate(void* self);
extern "C" HID void pre_CoinUpdate(void* self);

DEFINE_PREHOOK(Shoot, pre_Shoot)
DEFINE_PREHOOK(FPSUpdate, pre_FPSUpdate)
DEFINE_PREHOOK(DayUpdate, pre_DayUpdate)
DEFINE_PREHOOK(InvUpdate, pre_InvUpdate)
DEFINE_PREHOOK(CraftUpdate, pre_CraftUpdate)
DEFINE_PREHOOK(CoinUpdate, pre_CoinUpdate)

DEFINE_GUARD(GuardApply)
DEFINE_GUARD(GuardApplyLower)
DEFINE_GUARD(GuardDirect)
DEFINE_GUARD(GuardRPC)

// =====================================================================
//  [1][6][8] Shoot: патроны и усиление оружия
//  поля FPSWeaponEquipment: HoldFire 0x60, FireRate 0x64, Spread 0x68, Damage 0x70,
//  KickPower 0x78, MaxPenetrate 0x80, Distance 0x84, InfinityAmmo 0xDC, panicfire 0xE8
// =====================================================================
extern "C" HID void pre_Shoot(void* self)
{
    uintptr_t t = (uintptr_t)self;
    if (!t) return;

    if (C.ammo)     *(uint8_t*)(t + 0xDC) = 1;
    if (C.autoFire) *(uint8_t*)(t + 0x60) = 1;
    if (C.spread)   { *(uint32_t*)(t + 0x68) = 0; *(uint32_t*)(t + 0xE8) = 0; }
    if (C.recoil)   *(uint64_t*)(t + 0x78) = 0;
    if (C.dmg)      *(int32_t*)(t + 0x70) = std::max(1, std::min(99999, C.damage));
    if (C.pen)      *(int32_t*)(t + 0x80) = std::max(1, std::min(50, C.penetrate));
    if (C.dist)     *(float*)(t + 0x84) = std::max(10.0f, std::min(3000.0f, C.distance));
    if (C.rate)     *(float*)(t + 0x64) = std::max(0.02f, std::min(1.0f, C.fireRate));
}

// =====================================================================
//  [3][4][5][7] FPSController.Update: здоровье, стамина, скорость, FOV
//  this+0x20 = персонаж (HP на +0x20, HPmax +0x28, флаг +0x44, стамина +0x16C, макс +0x174)
//  this+0x28 = мотор (maxForward/Sideways/Backwards на +0x28/+0x2C/+0x30)
// =====================================================================
typedef uint64_t (*OpImplicitFn)(int32_t value, void* methodInfo);
static OpImplicitFn g_opImplicit = nullptr;

struct ScaledField
{
    float orig = 0.0f;
    // on: пишем orig*mult (исходное значение запоминается), off: возвращаем исходное
    void apply(float* p, bool on, float mult)
    {
        if (on)
        {
            float cur = *p;
            if (orig == 0.0f)
            {
                if (cur <= 0.0f) return;
                orig = cur;
            }
            *p = orig * mult;
        }
        else if (orig != 0.0f)
        {
            *p = orig;
            orig = 0.0f;
        }
    }
};
static ScaledField s_moveSpeed, s_moveSpeedMax, s_maxFwd, s_maxSide, s_maxBack, s_fovTemp, s_fovTarget;

extern "C" HID void pre_FPSUpdate(void* self)
{
    uintptr_t t = (uintptr_t)self;
    if (!t) return;

    uintptr_t c = *(uintptr_t*)(t + 0x20);
    if (!c) return;
    uintptr_t m = *(uintptr_t*)(t + 0x28);

    g_player = c;   // охранники урона сравнивают this с этим указателем

    // здоровье: HP = HPmax через родной ProtectedInt.op_Implicit(Int32)
    if (C.god && g_opImplicit && *(uint8_t*)(c + 0x44))
    {
        int32_t hpMax = *(int32_t*)(c + 0x28);
        if (hpMax)
            *(uint64_t*)(c + 0x20) = g_opImplicit(hpMax, nullptr);
    }

    // стамина = StaminaMax (ProtectedInt: два dword на +0x16C / +0x170)
    if (C.stamina && g_opImplicit)
    {
        int32_t sMax = *(int32_t*)(c + 0x174);
        if (sMax)
        {
            uint64_t v = g_opImplicit(sMax, nullptr);
            *(uint32_t*)(c + 0x16C) = (uint32_t)v;
            *(uint32_t*)(c + 0x170) = (uint32_t)(v >> 32);
        }
    }

    float sp = std::max(0.2f, std::min(6.0f, C.speed));
    float fv = std::max(0.6f, std::min(1.6f, C.fov));

    // скорость: поля персонажа
    s_moveSpeed.apply((float*)(c + 0x108), C.spdc, sp);
    s_moveSpeedMax.apply((float*)(c + 0x10C), C.spdc, sp);

    // скорость: поля мотора
    if (m)
    {
        s_maxFwd.apply((float*)(m + 0x28), C.spdm, sp);
        s_maxSide.apply((float*)(m + 0x2C), C.spdm, sp);
        s_maxBack.apply((float*)(m + 0x30), C.spdm, sp);
    }

    // FOV
    s_fovTemp.apply((float*)(t + 0xA4), C.fovt, fv);
    if (!*(uint8_t*)(t + 0xAC))   // не во время прицеливания
        s_fovTarget.apply((float*)(t + 0xA8), C.fovg, fv);
}

// =====================================================================
//  [9] Заморозка времени суток: DayNightCycle.Freeze (+0x55)
// =====================================================================
static bool s_dayFrozen = false;
extern "C" HID void pre_DayUpdate(void* self)
{
    uintptr_t t = (uintptr_t)self;
    if (!t) return;

    if (C.freeze) { *(uint8_t*)(t + 0x55) = 1; s_dayFrozen = true; }
    else if (s_dayFrozen) { *(uint8_t*)(t + 0x55) = 0; s_dayFrozen = false; }
}

// =====================================================================
//  [10] Крафт: правка данных рецептов (быстрый крафт 0.05 сек)
//  Менеджер: список рецептов на +0x20. ItemCrafter: CraftTime +0x28. ItemCoinCrafter: CraftTime +0x20.
// =====================================================================
static uintptr_t g_craftMgr = 0, g_coinMgr = 0;            // this менеджеров (запоминают хуки)
static std::unordered_map<uintptr_t, float> g_craftOrig[2];
static uintptr_t g_craftOwner[2] = {0, 0};
static constexpr float FAST_TIME = 0.05f;

static void CraftTick(int kind, uintptr_t mgr)
{
    static int counter[2] = {0, 0};
    if ((++counter[kind] % 60) != 0) return;               // раз в ~секунду

    auto& store = g_craftOrig[kind];
    if (g_craftOwner[kind] != mgr) { store.clear(); g_craftOwner[kind] = mgr; }

    if (!C.craftFast)
    {
        for (auto& kv : store)   // вернуть, только если там всё ещё наше значение
        {
            float cur = 0;
            if (SafeRead(kv.first, &cur, 4) && std::fabs(cur - FAST_TIME) < 1e-5f)
                *(float*)kv.first = kv.second;
        }
        store.clear();
        return;
    }

    uintptr_t arr = 0;
    std::vector<uintptr_t> list;
    if (!RdPtr(mgr + 0x20, arr) || !ReadArray(arr, 400, list)) return;

    const uintptr_t timeOff = (kind == 0) ? 0x28 : 0x20;
    for (uintptr_t c : list)
    {
        uintptr_t a = c + timeOff;
        float cur = 0;
        if (!SafeRead(a, &cur, 4)) continue;
        if (cur > FAST_TIME + 1e-5f && cur < 100000.0f)
        {
            store[a] = cur;
            *(float*)a = FAST_TIME;
        }
    }
}

extern "C" HID void pre_CraftUpdate(void* self)
{
    g_craftMgr = Untag((uintptr_t)self);
    CraftTick(0, g_craftMgr);
}

extern "C" HID void pre_CoinUpdate(void* self)
{
    g_coinMgr = Untag((uintptr_t)self);
    CraftTick(1, g_coinMgr);
}

// =====================================================================
//  [11] Выдача предметов и бесконечный инвентарь: CharacterInventory.Update
// =====================================================================
typedef void (*AddByIndexFn)(void* self, int32_t index, int32_t num, int32_t numtag, void* methodInfo);
static AddByIndexFn g_addByIndex = nullptr;

struct GiveReq { int index, num, tag; };
static std::mutex g_giveMx;
static std::vector<GiveReq> g_give;
static std::atomic<int> g_givePending{0};
static std::atomic<int> g_giveDone{0};

static uintptr_t g_lastInv = 0;    // this последнего Update (запасной вариант)

// инвентарь игрока: менеджер крафта держит его на +0x30
static uintptr_t PlayerInventory()
{
    uintptr_t m = g_craftMgr;
    if (m)
    {
        uint64_t raw = 0;
        if (SafeRead(m + 0x30, &raw, 8) && Plausible(Untag((uintptr_t)raw)))
            return (uintptr_t)raw;
    }
    return g_lastInv;
}

static constexpr uintptr_t INV_LIMITED = 0x90, INV_LIMITED_SLOT = 0x94;
static constexpr int32_t INF_SLOTS = 999;
static struct { uintptr_t inv = 0; uint8_t lim = 0; int32_t slot = 0; bool valid = false; } s_infOrig;

extern "C" HID void pre_InvUpdate(void* self)
{
    uintptr_t t = (uintptr_t)self;
    g_lastInv = t;

    int pending = g_givePending.load();
    bool restore = s_infOrig.valid && !C.infInv;
    if (!C.infInv && !restore && pending == 0) return;

    uintptr_t target = PlayerInventory();
    if (!target || target != t) return;

    // ♾ бесконечный инвентарь: Limited = false, LimitedSlot = 999
    uint8_t lim = *(uint8_t*)(t + INV_LIMITED);
    int32_t slot = *(int32_t*)(t + INV_LIMITED_SLOT);
    if (C.infInv)
    {
        if (!(lim > 1 || slot < 0 || slot > 100000) && !(lim == 0 && slot >= INF_SLOTS))
        {
            if (!s_infOrig.valid || s_infOrig.inv != t)
                s_infOrig = {t, lim, slot, true};
            *(uint8_t*)(t + INV_LIMITED) = 0;
            *(int32_t*)(t + INV_LIMITED_SLOT) = INF_SLOTS;
        }
    }
    else if (restore)
    {
        if (s_infOrig.inv == t && lim == 0 && slot == INF_SLOTS)
        {
            *(uint8_t*)(t + INV_LIMITED) = s_infOrig.lim;
            *(int32_t*)(t + INV_LIMITED_SLOT) = s_infOrig.slot;
        }
        s_infOrig.valid = false;
    }

    // выдача предметов: не больше 8 за кадр
    if (pending > 0 && g_addByIndex)
    {
        std::vector<GiveReq> batch;
        {
            std::lock_guard<std::mutex> lk(g_giveMx);
            size_t n = std::min<size_t>(8, g_give.size());
            batch.assign(g_give.begin(), g_give.begin() + n);
            g_give.erase(g_give.begin(), g_give.begin() + n);
        }
        for (const GiveReq& r : batch)
        {
            g_addByIndex(self, r.index, r.num, r.tag, nullptr);
            g_givePending--;
            g_giveDone++;
        }
    }
}

// =====================================================================
//  Список предметов (ItemManager.ItemsList): чтение из памяти игры
//  CharacterInventory.itemManager +0x20 -> ItemManager.ItemsList +0x20
//  ItemData: ImageSprite +0x20, name +0x28, tag +0x54, id +0x60
// =====================================================================
struct ItemInfo
{
    int index;
    std::string name, id;
    int tag;
    bool secret;
    int cat;
};
static std::vector<ItemInfo> g_items;
static uintptr_t g_itemsKey = 0;

static std::string Utf16ToUtf8(const uint16_t* s, size_t n)
{
    std::string o;
    for (size_t i = 0; i < n; i++)
    {
        uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000)
        {
            c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00);
            i++;
        }
        if (c < 0x80) o += (char)c;
        else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F)); }
        else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 0x3F)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F)); }
    }
    return o;
}

// System.String*: длина int32 на +0x10, символы UTF-16 с +0x14
static bool ReadIl2Str(uintptr_t p, std::string& out)
{
    out.clear();
    p = Untag(p);
    uint32_t len = 0;
    if (!Plausible(p) || !Rd32(p + 0x10, len) || len < 1 || len > 80) return false;
    uint16_t buf[80];
    if (!SafeRead(p + 0x14, buf, (size_t)len * 2)) return false;
    out = Utf16ToUtf8(buf, len);
    return true;
}

// --- категории (вместо значков 🔫 💊 ... : в шрифте ImGui нет эмодзи) ---
struct CatRule { const char* name; std::vector<const char*> tokens; std::vector<const char*> words; };
static const CatRule CAT_RULES[] = {
    {"Патроны",       {"ammo", "bullet", "magazine", "патрон", "магазин", "gauge", "cartridge"}, {"rounds", "shell", "clip"}},
    {"Свет/техника",  {"flashlight", "battery", "radio", "phone", "generator", "фонар", "батаре", "радио", "телефон", "генератор", "lamp", "лампа", "walkie"}, {"torch"}},
    {"Медицина",      {"medkit", "bandage", "pill", "syringe", "antibiotic", "antiviral", "vaccine", "aid", "cure", "morphine", "аптеч", "бинт", "таблет", "шприц", "лекарств", "антибиот", "вакцин", "heal", "medic"}, {"med"}},
    {"Напитки",       {"water", "bottle", "juice", "soda", "drink", "milk", "energy", "beer", "coffee", "вода", "воды", "бутыл", "сок", "молок", "напит", "пиво", "кофе"}, {"cola", "tea"}},
    {"Еда",           {"beans", "bread", "meat", "fish", "apple", "food", "chips", "soup", "tuna", "candy", "chocolate", "conserv", "fruit", "carrot", "berry", "еда", "консерв", "хлеб", "мясо", "рыб", "яблок", "суп", "тушен", "шоколад", "fries", "burger", "pizza", "cheese", "sausage"}, {"can", "egg", "corn"}},
    {"Оружие",        {"pistol", "rifle", "shotgun", "smg", "sniper", "glock", "revolver", "uzi", "mp5", "carbine", "musket", "crossbow", "bow", "пистолет", "винтов", "автомат", "дробов", "ружь", "снайпер", "арбалет", "лук", "m4a1", "kalashnikov", "ak47", "ak-47", "ak74", "ak-74", "m16", "deagle", "weapon", "оружи"}, {"gun", "ak", "m4"}},
    {"Холодное",      {"knife", "machete", "sword", "katana", "нож", "мачете", "меч", "катана"}, {}},
    {"Инструменты",   {"hammer", "crowbar", "shovel", "pickaxe", "axe", "молот", "топор", "лом", "лопат", "кирка", "wrench", "ключ гаеч"}, {"bat", "pipe"}},
    {"Броня",         {"armor", "vest", "helmet", "shield", "брон", "жилет", "шлем", "щит"}, {}},
    {"Одежда",        {"shirt", "pants", "jacket", "hat", "boots", "shoes", "mask", "gloves", "backpack", "bag", "рюкзак", "курт", "ботин", "маск", "перчат", "кепк", "футбол", "штаны", "одежд", "jeans", "hoodie", "cap", "coat", "scarf"}, {}},
    {"Постройки",     {"barricade", "wall", "door", "fence", "turret", "trap", "mine", "tent", "campfire", "bed", "barrel", "chest", "table", "стен", "дверь", "забор", "ловушк", "мина", "палатк", "костёр", "костер", "кровать", "бочк", "ящик", "сундук", "стол", "window", "окно", "ladder", "лестниц"}, {"box", "fire"}},
    {"Транспорт",     {"engine", "wheel", "tire", "motor", "vehicle", "машин", "колес", "двигател", "шина", "fuel", "gas", "канистр", "топлив", "бензин", "car"}, {}},
    {"Деньги",        {"coin", "cash", "money", "gold", "монет", "деньг", "золот", "gem", "diamond", "кристалл", "алмаз"}, {}},
    {"Ключи/доки",    {"key", "card", "note", "map", "book", "ключ", "карта", "записк", "книг", "document", "docs"}, {}},
    {"Ресурсы",       {"wood", "plank", "nail", "metal", "scrap", "iron", "stone", "rope", "cloth", "wire", "tape", "gear", "screw", "tool", "plastic", "brick", "cement", "glass", "дерев", "доск", "гвозд", "метал", "желез", "камен", "верев", "ткан", "провод", "скотч", "инструмент", "пластик", "кирпич", "стекл", "resource", "ресурс", "part", "запчаст"}, {}},
};
static constexpr int N_RULES = (int)(sizeof(CAT_RULES) / sizeof(CAT_RULES[0]));
static constexpr int CAT_OTHER = N_RULES;        // "Прочее"
static constexpr int CAT_SECRET = N_RULES + 1;   // "Скрытые"

static const char* CatName(int c)
{
    if (c == CAT_OTHER) return "Прочее";
    if (c == CAT_SECRET) return "Скрытые";
    return CAT_RULES[c].name;
}

static std::string LowerUtf8(const std::string& s)
{
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++)
    {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') { o += (char)(c + 32); continue; }
        if (c == 0xD0 && i + 1 < s.size())   // кириллица А-Я, Ё
        {
            unsigned char d = (unsigned char)s[i + 1];
            if (d >= 0x90 && d <= 0x9F) { o += (char)0xD0; o += (char)(d + 0x20); i++; continue; }
            if (d >= 0xA0 && d <= 0xAF) { o += (char)0xD1; o += (char)(d - 0xA0 + 0x80); i++; continue; }
            if (d == 0x81) { o += (char)0xD1; o += (char)0x91; i++; continue; }
        }
        o += (char)c;
    }
    return o;
}

static bool IsAlnumA(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

static bool HasWord(const std::string& t, const char* w)   // аналог %f[%w]tok%f[%W]
{
    size_t L = strlen(w), pos = 0;
    while ((pos = t.find(w, pos)) != std::string::npos)
    {
        bool l = (pos == 0) || !IsAlnumA(t[pos - 1]);
        bool r = (pos + L >= t.size()) || !IsAlnumA(t[pos + L]);
        if (l && r) return true;
        pos++;
    }
    return false;
}

static int Categorize(const ItemInfo& it)
{
    if (it.secret) return CAT_SECRET;
    std::string t = LowerUtf8(it.name + " " + it.id);
    for (int i = 0; i < N_RULES; i++)
    {
        for (const char* tok : CAT_RULES[i].tokens)
            if (t.find(tok) != std::string::npos) return i;
        for (const char* w : CAT_RULES[i].words)
            if (HasWord(t, w)) return i;
    }
    return CAT_OTHER;
}

static const char* SECRET_WORDS[] = {"test", "debug", "secret", "hidden", "admin", "cheat", "dummy", "placeholder",
                                     "example", "unused", "тест", "секрет", "скрыт", "служеб", "temp"};

static bool LoadItems(uintptr_t inv)
{
    uintptr_t im = 0, lst = 0;
    if (!RdPtr(inv + 0x20, im) || !Plausible(im)) return false;   // CharacterInventory.itemManager
    if (!RdPtr(im + 0x20, lst) || !Plausible(lst)) return false;  // ItemManager.ItemsList
    if (lst == g_itemsKey && !g_items.empty()) return true;       // уже прочитан

    uint32_t n = 0;
    if (!Rd32(lst + 0x18, n) || n < 1 || n > 1500) return false;

    std::vector<uint64_t> ptrs(n);
    if (!SafeRead(lst + 0x20, ptrs.data(), (size_t)n * 8)) return false;

    std::vector<ItemInfo> out;
    for (uint32_t i = 0; i < n; i++)
    {
        uintptr_t it = Untag((uintptr_t)ptrs[i]);
        if (!Plausible(it)) continue;

        uint8_t blk[0x48];   // ItemData +0x20 .. +0x68 одним чтением
        if (!SafeRead(it + 0x20, blk, sizeof(blk))) continue;
        uint64_t sprite = *(uint64_t*)(blk + 0x00);
        uint64_t namePtr = *(uint64_t*)(blk + 0x08);
        int32_t tag = *(int32_t*)(blk + 0x34);
        uint64_t idPtr = *(uint64_t*)(blk + 0x40);

        ItemInfo info;
        info.index = (int)i;
        info.tag = tag;
        bool okName = ReadIl2Str((uintptr_t)namePtr, info.name);
        bool okId = ReadIl2Str((uintptr_t)idPtr, info.id);
        if (!okName || info.name.empty()) info.name = "?";
        if (!okId) info.id = "?";

        std::string low = LowerUtf8((okName ? info.name : "") + " " + (okId ? info.id : ""));
        info.secret = (sprite == 0) || !okName || info.name == "?";
        for (const char* w : SECRET_WORDS)
            if (low.find(w) != std::string::npos) { info.secret = true; break; }
        info.cat = Categorize(info);
        out.push_back(std::move(info));
    }

    g_items = std::move(out);
    g_itemsKey = lst;
    return !g_items.empty();
}

// =====================================================================
//  Установка хуков
// =====================================================================
static bool InstallOne(const char* name, uintptr_t off, void* stub, void** orig, bool optional = false)
{
    g_hooksTotal++;
    int r = DobbyHook((void*)Addr(off), stub, orig);
    if (r == 0)
    {
        g_hooksOk++;
        LOGI("[+] hook %s @%lx OK", name, (unsigned long)off);
        return true;
    }
    LOGE("[!] hook %s @%lx failed (%d)%s", name, (unsigned long)off, r, optional ? " [optional]" : "");
    if (optional) { g_hooksTotal--; return false; }
    g_hooksFailed += std::string(g_hooksFailed.empty() ? "" : ", ") + name;
    return false;
}

static void InstallHooks()
{
    g_opImplicit = (OpImplicitFn)Addr(OFF::opImplicit);
    g_addByIndex = (AddByIndexFn)Addr(OFF::AddByIndex);

    InstallOne("Shoot",       OFF::Shoot,       (void*)stub_Shoot,       &g_orig_Shoot);
    InstallOne("FPSUpdate",   OFF::FPSUpdate,   (void*)stub_FPSUpdate,   &g_orig_FPSUpdate);
    InstallOne("DayUpdate",   OFF::DayUpdate,   (void*)stub_DayUpdate,   &g_orig_DayUpdate);
    InstallOne("InvUpdate",   OFF::InvUpdate,   (void*)stub_InvUpdate,   &g_orig_InvUpdate);
    InstallOne("CraftUpdate", OFF::CraftUpdate, (void*)stub_CraftUpdate, &g_orig_CraftUpdate);
    InstallOne("CoinUpdate",  OFF::CoinUpdate,  (void*)stub_CoinUpdate,  &g_orig_CoinUpdate);

    InstallOne("DamageManager.ApplyDamage",     OFF::dmgApply,  (void*)stub_GuardApply,      &g_orig_GuardApply);
    InstallOne("DamageManager.applyDamage",     OFF::dmgapply,  (void*)stub_GuardApplyLower, &g_orig_GuardApplyLower);
    InstallOne("DamageManager.DirectDamage",    OFF::dmgDirect, (void*)stub_GuardDirect,     &g_orig_GuardDirect, true);
    InstallOne("DamageManager.DirectDamageRPC", OFF::dmgRPC,    (void*)stub_GuardRPC,        &g_orig_GuardRPC);

    g_hooksDone = true;
}

// ищем базу libil2cpp.so: берём тот диапазон, где по оффсету лежит get_AmmoHave
// (LDR W0,[X0,#0x98] ; RET) или патч старых версий (MOV W0,#imm ; RET)
static bool SigAt(uintptr_t base)
{
    uint32_t w[2];
    if (!SafeRead(base + OFF::get_AmmoHave, w, 8)) return false;
    if (w[0] == 0xB9409800 && w[1] == ARM64_RET) return true;
    return w[1] == ARM64_RET && (w[0] & 0xFFE0001F) == 0x52800000;
}

static uintptr_t LocateBase()
{
    FILE* fp = fopen("/proc/self/maps", "r");
    if (!fp) return 0;

    std::vector<uintptr_t> cands;
    char line[1024];
    while (fgets(line, sizeof(line), fp))
    {
        if (!strstr(line, "libil2cpp.so")) continue;
        uintptr_t start = (uintptr_t)strtoull(line, nullptr, 16);
        if (std::find(cands.begin(), cands.end(), start) == cands.end())
            cands.push_back(start);
    }
    fclose(fp);

    for (uintptr_t c : cands)
        if (SigAt(c)) return c;
    return 0;
}

static void ThreadHooks()
{
    LOGI("[+] Waiting for libil2cpp.so ...");
    uintptr_t b;
    while ((b = LocateBase()) == 0)
        std::this_thread::sleep_for(std::chrono::seconds(2));

    g_base = b;
    g_baseOk = true;
    LOGI("[+] libil2cpp base: %lx", (unsigned long)g_base);

    InstallHooks();
}

// =====================================================================
//  Меню ImGui
// =====================================================================
static std::mutex imgui_input_mutex;
static std::atomic<bool> s_InitializeGUI{false};

static int g_catFilter = -1;        // -1 = все
static bool g_onlySecret = false;
static int g_page = 0;
static std::unordered_set<int> g_sel;
static int g_giveNum = 1, g_giveTag = 0;
static std::string g_msg;
static double g_msgUntil = 0.0;
static double g_nextAutoLoad = 0.0;

static void Toast(const std::string& s)
{
    g_msg = s;
    g_msgUntil = ImGui::GetTime() + 4.0;
}

static void MenuFeatures()
{
    ImGui::SeparatorText("Игрок");
    if (ImGui::Checkbox("Здоровье не тратится (+ урон игроку не проходит)", &C.god)) {}
    ImGui::Checkbox("Стамина не тратится", &C.stamina);
    if (ImGui::Checkbox("Голод/жажда/вирус не растут", &C.needs)) SetRetGroup(NEEDS, C.needs);

    ImGui::SeparatorText("Зомби");
    if (ImGui::Checkbox("Зомби не атакуют и стоят", &C.zombie)) SetRetGroup(ZOMBIE, C.zombie);

    ImGui::SeparatorText("Оружие");
    ImGui::Checkbox("Бесконечные патроны", &C.ammo);
    ImGui::Checkbox("Без разброса", &C.spread);
    if (ImGui::Checkbox("Без отдачи", &C.recoil)) SetRetGroup(KICK, C.recoil);
    ImGui::Checkbox("Автоогонь", &C.autoFire);
    ImGui::Checkbox("Свой урон оружия", &C.dmg);
    ImGui::SliderInt("Урон", &C.damage, 1, 99999);
    ImGui::Checkbox("Пробивает цели", &C.pen);
    ImGui::SliderInt("Целей пробивает", &C.penetrate, 1, 50);
    ImGui::Checkbox("Своя дальность", &C.dist);
    ImGui::SliderFloat("Дальность", &C.distance, 10.0f, 3000.0f, "%.0f");
    ImGui::Checkbox("Скорострельность", &C.rate);
    ImGui::SliderFloat("Пауза между выстрелами, с", &C.fireRate, 0.02f, 1.0f, "%.2f");

    ImGui::SeparatorText("Скорость и FOV");
    ImGui::Checkbox("Скорость: поля персонажа", &C.spdc);
    ImGui::Checkbox("Скорость: поля мотора", &C.spdm);
    ImGui::SliderFloat("Скорость x", &C.speed, 0.2f, 6.0f, "%.2f");
    ImGui::Checkbox("FOV: fovTemp", &C.fovt);
    ImGui::Checkbox("FOV: fovTarget (без прицела)", &C.fovg);
    ImGui::SliderFloat("FOV x", &C.fov, 0.6f, 1.6f, "%.2f");

    ImGui::SeparatorText("Мир");
    ImGui::Checkbox("Заморозка времени суток", &C.freeze);
    ImGui::Checkbox("Быстрый крафт (0.05 с, предметы и монеты)", &C.craftFast);
    ImGui::TextDisabled("Крафт: открой окно крафта, рецепты правятся за пару секунд.");
}

static void MenuItems()
{
    uintptr_t inv = PlayerInventory();
    bool haveInv = inv != 0;

    ImGui::Checkbox("Бесконечный инвентарь (лимит слотов снят)", &C.infInv);

    if (haveInv) ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Инвентарь игрока найден");
    else ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Инвентарь не найден: зайди в мир (не в меню) и подожди пару секунд");

    double now = ImGui::GetTime();
    bool reload = ImGui::Button("Обновить список предметов");
    if (haveInv && (reload || (g_items.empty() && now >= g_nextAutoLoad)))
    {
        g_nextAutoLoad = now + 2.0;
        if (reload) { g_itemsKey = 0; }
        if (LoadItems(inv)) { if (reload) Toast("Предметов: " + std::to_string(g_items.size())); }
        else if (reload) Toast("Список не прочитан (ItemManager). Попробуй ещё раз в игре.");
    }
    if (g_items.empty()) { ImGui::TextDisabled("Список пуст."); return; }

    int nSecret = 0;
    for (auto& it : g_items) if (it.secret) nSecret++;
    ImGui::Text("Всего: %d, скрытых/служебных: %d", (int)g_items.size(), nSecret);

    // фильтр по категории
    const char* cur = g_catFilter < 0 ? "Все" : CatName(g_catFilter);
    if (ImGui::BeginCombo("Категория", cur))
    {
        if (ImGui::Selectable("Все", g_catFilter < 0)) { g_catFilter = -1; g_page = 0; }
        for (int c = 0; c <= CAT_SECRET; c++)
            if (ImGui::Selectable(CatName(c), g_catFilter == c)) { g_catFilter = c; g_page = 0; }
        ImGui::EndCombo();
    }
    if (ImGui::Checkbox("Только скрытые/служебные", &g_onlySecret)) g_page = 0;

    std::vector<const ItemInfo*> view;
    for (auto& it : g_items)
    {
        if (g_onlySecret && !it.secret) continue;
        if (g_catFilter >= 0 && it.cat != g_catFilter) continue;
        view.push_back(&it);
    }

    constexpr int PER_PAGE = 10;
    int pages = std::max(1, ((int)view.size() + PER_PAGE - 1) / PER_PAGE);
    g_page = std::max(0, std::min(g_page, pages - 1));

    if (ImGui::Button("<  Назад")) g_page = std::max(0, g_page - 1);
    ImGui::SameLine();
    ImGui::Text("Стр. %d / %d  (%d шт.)", g_page + 1, pages, (int)view.size());
    ImGui::SameLine();
    if (ImGui::Button("Вперёд  >")) g_page = std::min(pages - 1, g_page + 1);

    int from = g_page * PER_PAGE, to = std::min((int)view.size(), from + PER_PAGE);
    for (int i = from; i < to; i++)
    {
        const ItemInfo& it = *view[i];
        ImGui::PushID(it.index);
        bool on = g_sel.count(it.index) > 0;
        char label[256];
        snprintf(label, sizeof(label), "[%s] %s  (%s)###item", CatName(it.cat), it.name.c_str(), it.id.c_str());
        if (ImGui::Checkbox(label, &on))
        {
            if (on) g_sel.insert(it.index); else g_sel.erase(it.index);
        }
        ImGui::PopID();
    }

    if (ImGui::Button("Отметить страницу"))
        for (int i = from; i < to; i++) g_sel.insert(view[i]->index);
    ImGui::SameLine();
    if (ImGui::Button("Снять отметки")) g_sel.clear();

    ImGui::Separator();
    ImGui::InputInt("Количество", &g_giveNum, 1, 100);
    g_giveNum = std::max(1, std::min(99999, g_giveNum));
    if (ImGui::Button("1")) g_giveNum = 1;
    ImGui::SameLine(); if (ImGui::Button("10")) g_giveNum = 10;
    ImGui::SameLine(); if (ImGui::Button("100")) g_giveNum = 100;
    ImGui::SameLine(); if (ImGui::Button("1000")) g_giveNum = 1000;
    ImGui::SameLine(); if (ImGui::Button("9999")) g_giveNum = 9999;
    ImGui::InputInt("NumTag (0 = как у предмета)", &g_giveTag, 1, 10);
    g_giveTag = std::max(0, g_giveTag);

    char btn[96];
    snprintf(btn, sizeof(btn), "Выдать выбранные (%d)", (int)g_sel.size());
    if (ImGui::Button(btn))
    {
        if (!haveInv) Toast("Инвентарь игрока не найден");
        else if (g_sel.empty()) Toast("Ничего не отмечено");
        else
        {
            int cnt = 0;
            {
                std::lock_guard<std::mutex> lk(g_giveMx);
                for (auto& it : g_items)
                {
                    if (!g_sel.count(it.index)) continue;
                    g_give.push_back({it.index, g_giveNum, g_giveTag != 0 ? g_giveTag : it.tag});
                    g_givePending++;
                    cnt++;
                }
            }
            Toast("В очереди: " + std::to_string(cnt) + " (по " + std::to_string(g_giveNum) + " шт.)");
        }
    }
    int pend = g_givePending.load();
    if (pend > 0) ImGui::Text("Выдаётся... осталось: %d", pend);
    else if (g_giveDone > 0) ImGui::TextDisabled("Выдано за сессию: %d", g_giveDone.load());
}

static void DisableAll()
{
    C.ammo = C.zombie = C.needs = C.god = C.stamina = false;
    C.spread = C.recoil = C.autoFire = C.dmg = C.pen = C.dist = false;
    C.spdc = C.spdm = C.fovt = C.fovg = C.rate = C.freeze = false;
    C.craftFast = C.infInv = false;
    SetRetGroup(ZOMBIE, false);
    SetRetGroup(NEEDS, false);
    SetRetGroup(KICK, false);
    {
        std::lock_guard<std::mutex> lk(g_giveMx);
        g_givePending -= (int)g_give.size();
        g_give.clear();
    }
    Toast("Всё снято");
}

static void MenuStatus()
{
    if (!g_baseOk)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Ждём libil2cpp.so / оффсеты не совпали (игра обновилась?)");
    }
    else if (!g_hooksDone)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.3f, 1.0f), "Ставлю хуки...");
    }
    else
    {
        ImGui::TextColored(g_hooksFailed.empty() ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                           "Хуки: %d/%d", g_hooksOk, g_hooksTotal);
        if (!g_hooksFailed.empty())
            ImGui::TextWrapped("Не встали: %s", g_hooksFailed.c_str());
    }

    if (ImGui::GetTime() < g_msgUntil)
        ImGui::TextColored(ImVec4(0.6f, 0.9f, 1.0f, 1.0f), "%s", g_msg.c_str());
}

// Радуга: красим рамку, заголовок, кнопки, вкладки, ползунки и галочки.
// Не трогаем: цвет текста (в т.ч. на кнопках), фон окна и фон полей ввода.
static void RainbowStyle()
{
    ImVec4* col = ImGui::GetStyle().Colors;
    float t = (float)ImGui::GetTime() * 0.25f;

    auto rgb = [&](float hueShift, float s, float v, float a = 1.0f) {
        float h = std::fmod(t + hueShift, 1.0f);
        float r, g, b;
        ImGui::ColorConvertHSVtoRGB(h, s, v, r, g, b);
        return ImVec4(r, g, b, a);
    };

    col[ImGuiCol_Border]               = rgb(0.00f, 1.0f, 1.00f);
    col[ImGuiCol_Separator]            = rgb(0.10f, 1.0f, 1.00f);
    col[ImGuiCol_TitleBg]              = rgb(0.00f, 1.0f, 0.55f);
    col[ImGuiCol_TitleBgActive]        = rgb(0.00f, 1.0f, 0.80f);
    col[ImGuiCol_TitleBgCollapsed]     = rgb(0.00f, 1.0f, 0.45f);

    col[ImGuiCol_Button]               = rgb(0.15f, 1.0f, 0.60f);
    col[ImGuiCol_ButtonHovered]        = rgb(0.15f, 1.0f, 0.80f);
    col[ImGuiCol_ButtonActive]         = rgb(0.15f, 1.0f, 1.00f);

    col[ImGuiCol_Tab]                  = rgb(0.30f, 1.0f, 0.45f);
    col[ImGuiCol_TabHovered]           = rgb(0.30f, 1.0f, 0.85f);
    col[ImGuiCol_TabActive]            = rgb(0.30f, 1.0f, 0.75f);
    col[ImGuiCol_TabUnfocused]         = rgb(0.30f, 1.0f, 0.35f);
    col[ImGuiCol_TabUnfocusedActive]   = rgb(0.30f, 1.0f, 0.55f);

    col[ImGuiCol_CheckMark]            = rgb(0.45f, 0.9f, 1.00f);
    col[ImGuiCol_SliderGrab]           = rgb(0.55f, 1.0f, 1.00f);
    col[ImGuiCol_SliderGrabActive]     = rgb(0.55f, 0.7f, 1.00f);

    col[ImGuiCol_ScrollbarGrab]        = rgb(0.65f, 1.0f, 0.80f);
    col[ImGuiCol_ScrollbarGrabHovered] = rgb(0.65f, 1.0f, 0.95f);
    col[ImGuiCol_ScrollbarGrabActive]  = rgb(0.65f, 0.8f, 1.00f);

    col[ImGuiCol_ResizeGrip]           = rgb(0.80f, 1.0f, 0.70f);
    col[ImGuiCol_ResizeGripHovered]    = rgb(0.80f, 1.0f, 0.90f);
    col[ImGuiCol_ResizeGripActive]     = rgb(0.80f, 0.8f, 1.00f);
}

static void OnRenderGUI()
{
    ImGuiIO& io = ImGui::GetIO();

    g_guardOn = C.god ? 1u : 0u;
    RainbowStyle();

    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.62f, io.DisplaySize.y * 0.88f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(20.0f, 20.0f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("WithstandZ native v6-15", nullptr, ImGuiWindowFlags_NoSavedSettings))
    {
        MenuStatus();

        if (ImGui::Button("Снять всё")) DisableAll();
        ImGui::Separator();

        if (ImGui::BeginTabBar("MainTabBar"))
        {
            if (ImGui::BeginTabItem("Функции"))
            {
                MenuFeatures();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Предметы"))
            {
                MenuItems();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

static void MeccaStyle()
{
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    style.WindowRounding = 12.0f;
    style.FrameRounding = 6.0f;
    style.WindowBorderSize = 2.0f;   // рамка окна (красится радугой)
    style.FrameBorderSize = 1.0f;

    colors[ImGuiCol_WindowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.85f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.50f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.80f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.90f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(1.00f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.40f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.60f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.80f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.00f, 0.00f, 1.00f);

    colors[ImGuiCol_Tab] = ImVec4(0.20f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.80f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabActive] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabUnfocused] = ImVec4(0.10f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.40f, 0.00f, 0.00f, 1.00f);

    colors[ImGuiCol_ResizeGrip] = ImVec4(1.00f, 0.00f, 0.00f, 0.50f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(1.00f, 0.00f, 0.00f, 0.80f);
}

static void SetupImGUI(int width, int height)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;   // не писать imgui.ini
    io.DisplaySize = ImVec2((float)width, (float)height);

    ImGui::StyleColorsDark();
    ImGui_ImplOpenGL3_Init("#version 100");

    // Roboto содержит кириллицу; в ImGui 1.92 глифы подгружаются сами
    static const char* fonts[] = {
        "/system/fonts/Roboto-Medium.ttf", "/system/fonts/Roboto-Regular.ttf",
        "/system/fonts/NotoSans-Regular.ttf", "/system/fonts/DroidSans.ttf"};
    bool fontOk = false;
    for (const char* f : fonts)
    {
        if (access(f, R_OK) == 0 && io.Fonts->AddFontFromFileTTF(f, 32.0f) != nullptr) { fontOk = true; break; }
    }
    if (!fontOk) io.Fonts->AddFontDefault();

    MeccaStyle();
    ImGui::GetStyle().ScaleAllSizes(3.0f);
}

// ---------------------------------------------------------------------
//  eglSwapBuffers
// ---------------------------------------------------------------------
static EGLBoolean (*EglSwapBuffers)(EGLDisplay dpy, EGLSurface surface) = nullptr;

static EGLBoolean _EglSwapBuffers(EGLDisplay dpy, EGLSurface surface)
{
    if (eglGetCurrentContext() == EGL_NO_CONTEXT)
        return EglSwapBuffers(dpy, surface);

    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surface, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surface, EGL_HEIGHT, &h);

    if (!s_InitializeGUI)
    {
        SetupImGUI(w, h);
        s_InitializeGUI = true;
        LOGI("[+] ImGui initialized (%dx%d)", w, h);
    }

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)w, (float)h);

    static auto last = std::chrono::steady_clock::now();
    auto nowT = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(nowT - last).count();
    last = nowT;
    io.DeltaTime = dt > 0.0001f ? dt : 1.0f / 60.0f;

    ImGui_ImplOpenGL3_NewFrame();
    {
        std::lock_guard<std::mutex> lock(imgui_input_mutex);
        ImGui::NewFrame();
    }

    OnRenderGUI();

    ImGui::EndFrame();
    ImGui::Render();
    glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    return EglSwapBuffers(dpy, surface);
}

// ---------------------------------------------------------------------
//  Ввод: nativeInjectEvent (тач -> ImGui)
// ---------------------------------------------------------------------
static jboolean (*nativeInjectEvent)(JNIEnv*, jobject, jobject, jint) = nullptr;

static jboolean _nativeInjectEvent(JNIEnv* env, jobject instance, jobject event, jint aa)
{
    if (!nativeInjectEvent)
        return JNI_FALSE;

    static jclass motionEventClass = (jclass)env->NewGlobalRef(env->FindClass("android/view/MotionEvent"));

    // не MotionEvent (кнопка «назад» и т.п.) — отдаём игре как есть
    if (!event || !env->IsInstanceOf(event, motionEventClass))
        return nativeInjectEvent(env, instance, event, aa);

    static jmethodID id_getActionMasked = env->GetMethodID(motionEventClass, "getActionMasked", "()I");
    static jmethodID id_getX = env->GetMethodID(motionEventClass, "getX", "(I)F");
    static jmethodID id_getY = env->GetMethodID(motionEventClass, "getY", "(I)F");
    static jmethodID id_getButtonState = env->GetMethodID(motionEventClass, "getButtonState", "()I");
    static jmethodID id_getAxisValue = env->GetMethodID(motionEventClass, "getAxisValue", "(II)F");

    if (s_InitializeGUI)
    {
        ImGuiIO& io = ImGui::GetIO();

        std::lock_guard<std::mutex> lock(imgui_input_mutex);
        int action = env->CallIntMethod(event, id_getActionMasked);
        switch (action)
        {
            case AMOTION_EVENT_ACTION_DOWN:
            case AMOTION_EVENT_ACTION_UP:
            {
                float x = env->CallFloatMethod(event, id_getX, 0);
                float y = env->CallFloatMethod(event, id_getY, 0);

                io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
                io.AddMousePosEvent(x, y);
                io.AddMouseButtonEvent(0, action == AMOTION_EVENT_ACTION_DOWN);
                break;
            }
            case AMOTION_EVENT_ACTION_BUTTON_PRESS:
            case AMOTION_EVENT_ACTION_BUTTON_RELEASE:
            {
                int32_t button_state = env->CallIntMethod(event, id_getButtonState);
                io.AddMouseButtonEvent(0, (button_state & AMOTION_EVENT_BUTTON_PRIMARY) != 0);
                io.AddMouseButtonEvent(1, (button_state & AMOTION_EVENT_BUTTON_SECONDARY) != 0);
                io.AddMouseButtonEvent(2, (button_state & AMOTION_EVENT_BUTTON_TERTIARY) != 0);
                io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
                break;
            }
            case AMOTION_EVENT_ACTION_HOVER_MOVE:
            case AMOTION_EVENT_ACTION_MOVE:
            {
                float x = env->CallFloatMethod(event, id_getX, 0);
                float y = env->CallFloatMethod(event, id_getY, 0);
                io.AddMousePosEvent(x, y);
                break;
            }
            case AMOTION_EVENT_ACTION_SCROLL:
            {
                float scrollX = env->CallFloatMethod(event, id_getAxisValue, AMOTION_EVENT_AXIS_HSCROLL, 0);
                float scrollY = env->CallFloatMethod(event, id_getAxisValue, AMOTION_EVENT_AXIS_VSCROLL, 0);
                io.AddMouseWheelEvent(scrollX, scrollY);
                break;
            }
            default:
                break;
        }

        if (io.WantCaptureMouse)
            return JNI_TRUE;   // событие съело меню, игре не отдаём
    }

    return nativeInjectEvent(env, instance, event, aa);
}

static jint (*RegisterNatives)(JNIEnv*, jclass, const JNINativeMethod*, jint) = nullptr;

static jint _RegisterNatives(JNIEnv* env, jclass clazz, const JNINativeMethod* methods, jint nMethods)
{
    for (jint i = 0; i < nMethods; i++)
    {
        const JNINativeMethod* method = methods + i;
        if (strcmp(method->name, "nativeInjectEvent") == 0)
            DobbyHook(method->fnPtr, (void*)_nativeInjectEvent, (void**)&nativeInjectEvent);
    }

    return RegisterNatives(env, clazz, methods, nMethods);
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved)
{
    JNIEnv* env;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK)
        return JNI_ERR;

    DobbyHook((void*)env->functions->RegisterNatives, (void*)_RegisterNatives, (void**)&RegisterNatives);

    return JNI_VERSION_1_6;
}

// ---------------------------------------------------------------------
//  Запуск
// ---------------------------------------------------------------------
static void ThreadLoad()
{
    LOGI("[+] ThreadLoad initialized.");

    LOGI("[+] Waiting for UI.");
    void* addr = nullptr;
    while (addr == nullptr)
    {
        void* h = dlopen("libEGL.so", RTLD_NOW);
        if (h) addr = dlsym(h, "eglSwapBuffers");
        if (!addr) std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    DobbyHook(addr, (void*)_EglSwapBuffers, (void**)&EglSwapBuffers);

    ThreadHooks();
}

__attribute__((constructor))
static void Initialize()
{
    LOGI("[+] Initialize library.");

    std::thread thread(ThreadLoad);
    thread.detach();
}

__attribute__((destructor))
static void Destroy()
{
    LOGI("[+] Destruct library.");
}
