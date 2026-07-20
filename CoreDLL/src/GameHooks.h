#pragma once
#include <windows.h>
#include <atomic>
#include <string>

// ============================================================
// Sir Brante - Game Hook Declarations
// Assembly: _Scripts.Managers | Class: ParametersManager
// ============================================================

// --- Trainer State & Cheats ---
struct TrainerState {
    // Cheats
    std::atomic<bool> freezeWillpower{false};
    std::atomic<bool> freezeDeaths{false};
    std::atomic<bool> freezeHouseWealth{false};
    std::atomic<bool> freezeHouseRep{false};
    std::atomic<bool> freezeHouseUnity{false};
    std::atomic<bool> maxRelation{false};

    // Captured State
    std::atomic<uintptr_t> statsPtr{0};
    std::atomic<int> currentRelation{-999};
    std::atomic<int> spoofRelationValue{5};
};

extern TrainerState g_State;

// --- Hook Lifecycle ---
bool InstallHooks(void* getParamValueAddr, void* getCharRelationAddr);
void RemoveHooks();

// --- Read helpers (called by IPC for status report) ---
std::wstring ReadCharacterName(uintptr_t basePtr);  // [ptr+14]+18 Unicode
int  ReadStatValue(uintptr_t statsBase, int offset); // [statsBase+offset]+78
int  ReadRelationValue(uintptr_t relPtr);            // [relPtr+2C]
