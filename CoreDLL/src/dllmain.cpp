#include <windows.h>
#include <iostream>
#include <thread>
#include <memory>
#include <atomic>
#include "MonoResolver.h"
#include "IPCHandler.h"
#include "GameHooks.h"

// ============================================================
// Globals
// ============================================================
std::unique_ptr<MonoResolver> g_MonoResolver;
std::unique_ptr<IPCHandler>   g_IPCHandler;

FILE* fStdout = nullptr;
FILE* fStderr = nullptr;
HANDLE hUnloadEvent = nullptr;

std::atomic<bool> g_isUnloading   { false };
std::atomic<int>  g_ThreadsInHook { 0 };

#include <fstream>
// ============================================================
// Helper function to log to game directory
// ============================================================
void LogToFile(const std::string& msg) {
    std::ofstream ofs("SirBranteLog.txt", std::ios_base::app);
    if (ofs.is_open()) {
        ofs << msg << std::endl;
    }
}

// ============================================================
// Main Thread
// ============================================================
DWORD WINAPI MainThread(LPVOID lpParam) {
    HMODULE hModule = (HMODULE)lpParam;
    LogToFile("--- MainThread started ---");
    
    // Do NOT use AllocConsole/std::cout — Unity often crashes on stream redirection
    LogToFile("Creating hUnloadEvent...");
    hUnloadEvent = CreateEvent(NULL, TRUE, FALSE, NULL);

    LogToFile("Starting IPC Pipe...");
    g_IPCHandler = std::make_unique<IPCHandler>(L"\\\\.\\pipe\\SirBranteTrainer");
    g_IPCHandler->StartServer();
    LogToFile("IPC Pipe started successfully.");

    // 2. Init MonoResolver
    g_MonoResolver = std::make_unique<MonoResolver>();
    if (!g_MonoResolver->Init()) {
        LogToFile("MonoResolver failed - Mono not loaded yet, retrying in 3s...");
        Sleep(3000);
        g_MonoResolver->Init();
    }

    if (g_MonoResolver->IsInitialized()) {
        LogToFile("MonoResolver OK.");

        // 3. Resolve method addresses
        MonoImage* img = g_MonoResolver->GetImageFromAssembly("Assembly-CSharp");
        if (img) {
            const char* nsVariants[] = { "Scripts.Managers", "", "_Scripts.Managers" };
            void* getParamAddr = nullptr;
            void* getRelAddr   = nullptr;

            for (const char* ns : nsVariants) {
                if (!getParamAddr)
                    getParamAddr = g_MonoResolver->GetMethodAddress(img, ns, "ParametersManager", "GetParameterValue", -1);
                if (!getRelAddr)
                    getRelAddr = g_MonoResolver->GetMethodAddress(img, ns, "ParametersManager", "GetCharacterRelation", -1);
                if (getParamAddr && getRelAddr) {
                    LogToFile(std::string("Resolved via namespace: ") + ns);
                    break;
                }
            }

            char ptrLog[256];
            sprintf_s(ptrLog, "GetParameterValue @ %p, GetCharacterRelation @ %p", getParamAddr, getRelAddr);
            LogToFile(ptrLog);

            // 4. Install hooks
            if (!InstallHooks(getParamAddr, getRelAddr)) {
                LogToFile("Hook installation failed.");
            } else {
                LogToFile("Hooks installed successfully.");
            }
        } else {
            LogToFile("Assembly 'Assembly-CSharp' not found.");
        }
    } else {
        LogToFile("MonoResolver still failed after retry. Cheats disabled.");
    }

    // 5. Main loop
    LogToFile("Entering main loop...");
    while (WaitForSingleObject(hUnloadEvent, 100) == WAIT_TIMEOUT) {
        if (GetAsyncKeyState(VK_END) & 0x8000) break;
    }

    // 6. Cleanup
    g_isUnloading = true;
    LogToFile("Unloading...");

    g_IPCHandler->StopServer();

    while (g_ThreadsInHook > 0) std::this_thread::yield();

    RemoveHooks();
    g_IPCHandler.reset();
    g_MonoResolver.reset();

    if (hUnloadEvent) { CloseHandle(hUnloadEvent); hUnloadEvent = nullptr; }

    LogToFile("Thread exiting cleanly.");
    FreeLibraryAndExitThread(hModule, 0);
    return 0;
}

// ============================================================
// DLL Entry Point
// ============================================================
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason, LPVOID) {
    if (ul_reason == DLL_PROCESS_ATTACH) {
        // Clear log on fresh inject
        std::ofstream ofs("SirBranteLog.txt", std::ios_base::trunc);
        ofs << "DLL_PROCESS_ATTACH OK" << std::endl;
        ofs.close();

        DisableThreadLibraryCalls(hModule);
        HANDLE h = CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
        if (h) CloseHandle(h);
    }
    return TRUE;
}
