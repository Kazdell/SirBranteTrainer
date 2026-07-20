#include "GameHooks.h"
#include "MinHook.h"
#include <iostream>

// ============================================================
// Extern Hook Guard (defined in dllmain.cpp)
// ============================================================
extern std::atomic<int>  g_ThreadsInHook;
extern std::atomic<bool> g_isUnloading;

// ============================================================
// Cheat State
// ============================================================
TrainerState g_State;

// ============================================================
// Stat Offsets (from CT analysis)
// Access pattern: [statsBase + fieldOffset] + 0x78 -> value (int32)
// ============================================================
namespace StatOff {
    constexpr int Willpower    = 0x10;
    constexpr int Deaths       = 0x24;
    constexpr int HouseWealth  = 0x50;
    constexpr int HouseRep     = 0x58;
    constexpr int HouseUnity   = 0xB8;
}

// ============================================================
// Safe helpers
// ============================================================
template<typename T>
static bool SafeRead(uintptr_t addr, T* out) {
    __try { *out = *(T*)addr; return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}

template<typename T>
static bool SafeWrite(uintptr_t addr, T val) {
    __try { *(T*)addr = val; return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}

std::wstring ReadCharacterName(uintptr_t basePtr) {
    if (!basePtr) return L"Unknown";
    uintptr_t p1 = 0, p2 = 0;
    if (!SafeRead(basePtr + 0x14, &p1) || !p1) return L"Unknown";
    if (!SafeRead(p1 + 0x18, &p2) || !p2) return L"Unknown";
    return std::wstring(reinterpret_cast<wchar_t*>(p2));
}

int ReadStatValue(uintptr_t statsBase, int fieldOffset) {
    if (!statsBase) return -1;
    uintptr_t fieldPtr = 0;
    int val = 0;
    if (!SafeRead(statsBase + fieldOffset, &fieldPtr) || !fieldPtr) return -1;
    if (!SafeRead(fieldPtr + 0x78, &val)) return -1;
    return val;
}

int ReadRelationValue(uintptr_t relPtr) {
    if (!relPtr) return -1;
    int val = 0;
    SafeRead(relPtr + 0x2C, &val);
    return val;
}

static void ApplyStatFreeze(uintptr_t statsBase, int fieldOffset, int frozenVal) {
    if (!statsBase) return;
    uintptr_t fieldPtr = 0;
    if (!SafeRead(statsBase + 0x78, &fieldPtr) || !fieldPtr) return;
    SafeWrite(fieldPtr + fieldOffset, frozenVal);
}

// ============================================================
// Hook: ParametersManager::GetParameterValue
// Signature (Mono x64): rcx = this (character stats object)
// Called when player clicks Personality portrait
// ============================================================
typedef void* (*t_GetParameterValue)(void* self, void* param);
t_GetParameterValue o_GetParameterValue = nullptr;

void* hk_GetParameterValue(void* self, void* param) {
    if (g_isUnloading) return o_GetParameterValue(self, param);
    g_ThreadsInHook++;

    // Capture stats pointer
    g_State.statsPtr.store(reinterpret_cast<uintptr_t>(self));

    // Apply stat freezes if active
    uintptr_t base = g_State.statsPtr.load();
    if (base) {
        if (g_State.freezeWillpower.load())   ApplyStatFreeze(base, StatOff::Willpower, 10);
        if (g_State.freezeDeaths.load())      ApplyStatFreeze(base, StatOff::Deaths, 0);
        if (g_State.freezeHouseWealth.load()) ApplyStatFreeze(base, StatOff::HouseWealth, 10);
        if (g_State.freezeHouseRep.load())    ApplyStatFreeze(base, StatOff::HouseRep, 10);
        if (g_State.freezeHouseUnity.load())  ApplyStatFreeze(base, StatOff::HouseUnity, 10);
    } 
    
    void* result = o_GetParameterValue(self, param);
    g_ThreadsInHook--;
    return result;
}

// ============================================================
// Hook: ParametersManager::GetCharacterRelation
// ============================================================
typedef void* (*t_GetCharacterRelation)(void* self, void* relationEntry, void* charList);
t_GetCharacterRelation o_GetCharacterRelation = nullptr;

void* hk_GetCharacterRelation(void* self, void* relationEntry, void* charList) {
    if (g_isUnloading) return o_GetCharacterRelation(self, relationEntry, charList);
    g_ThreadsInHook++;

    // 1. Call original function to get the real relation value
    void* originalResult = o_GetCharacterRelation(self, relationEntry, charList);
    int realValue = (int)(intptr_t)originalResult;

    // 2. Safely capture the real value for the UI to display
    g_State.currentRelation.store(realValue);

    // 3. Spoof if cheat is active
    if (g_State.maxRelation.load()) {
        int spoofVal = g_State.spoofRelationValue.load();
        g_ThreadsInHook--;
        return (void*)(intptr_t)spoofVal; 
    }

    g_ThreadsInHook--;
    return originalResult;
}

// ============================================================
// Install / Remove
// ============================================================
bool InstallHooks(void* getParamValueAddr, void* getCharRelationAddr) {
    if (MH_Initialize() != MH_OK) {
        std::cerr << "[GameHooks] MH_Initialize failed.\n";
        return false;
    }

    bool ok = true;

    if (getParamValueAddr) {
        auto st = MH_CreateHook(getParamValueAddr, &hk_GetParameterValue,
                                reinterpret_cast<void**>(&o_GetParameterValue));
        if (st == MH_OK) MH_EnableHook(getParamValueAddr);
        else { std::cerr << "[GameHooks] Hook GetParameterValue failed: " << MH_StatusToString(st) << "\n"; ok = false; }
    }

    if (getCharRelationAddr) {
        auto st = MH_CreateHook(getCharRelationAddr, &hk_GetCharacterRelation,
                                reinterpret_cast<void**>(&o_GetCharacterRelation));
        if (st == MH_OK) MH_EnableHook(getCharRelationAddr);
        else { std::cerr << "[GameHooks] Hook GetCharacterRelation failed: " << MH_StatusToString(st) << "\n"; ok = false; }
    }

    std::cout << "[GameHooks] Hooks installed.\n";
    return ok;
}

void RemoveHooks() {
    MH_DisableHook(MH_ALL_HOOKS);
    MH_RemoveHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    std::cout << "[GameHooks] Hooks removed.\n";
}
