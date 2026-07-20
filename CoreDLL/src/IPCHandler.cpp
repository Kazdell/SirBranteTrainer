#include "IPCHandler.h"
#include "GameHooks.h"
#include <iostream>
#include <vector>
#include <string>
#include <atomic>

extern std::atomic<bool> g_isUnloading;
extern HANDLE hUnloadEvent;

const size_t MAX_JSON_SIZE = 1048576; // 1MB DoS guard

// SEH helpers are implemented in SEHHelpers.cpp
extern "C" uintptr_t SafeReadPtr(uintptr_t addr);
extern "C" bool SafeWriteInt(uintptr_t addr, int v);

// ============================================================
// Minimal JSON field extractor (no dependency)
// Finds "key": value  ->  returns string representation of value
// ============================================================
static std::string JsonGetStr(const std::string& json, const std::string& key) {
    std::string search = "\"" + key + "\"";
    size_t pos = json.find(search);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos);
    if (pos == std::string::npos) return "";
    pos = json.find_first_not_of(" \t\r\n", pos + 1);
    if (pos == std::string::npos) return "";

    if (json[pos] == '"') { // string value
        size_t end = json.find('"', pos + 1);
        return json.substr(pos + 1, end - pos - 1);
    }
    // bool / number value
    size_t end = json.find_first_of(",}\r\n", pos);
    std::string val = json.substr(pos, end - pos);
    // trim
    val.erase(val.find_last_not_of(" \t") + 1);
    return val;
}

static bool JsonGetBool(const std::string& json, const std::string& key) {
    return JsonGetStr(json, key) == "true";
}

// ============================================================
// ProcessCommand — Sir Brante Specific
// ============================================================
struct StatMapping {
    const char* name;
    int offset;
};
static const StatMapping g_Mappings[] = {
    // Core
    {"willpower", 0x10}, {"deaths", 0x24}, {"house_wealth", 0x50}, {"house_rep", 0x58}, {"house_unity", 0xB8},
    // Early Life
    {"perception", 0x88}, {"determination", 0x8C}, {"nobility", 0x90}, {"ingenuity", 0x94}, {"spirituality", 0x98},
    // Adult
    {"diplomacy", 0xE8}, {"valor", 0xF4}, {"theology", 0xF0}, {"eloquence", 0xFC}, {"manipulation", 0xEC}, {"scheming", 0xF8},
    // Path
    {"career", 0xBC}, {"justice", 0xC0}, {"inquisition", 0xC4}, {"tolerance", 0xC8}, {"unrest", 0xCC}, {"spy_network", 0xD0},
    // Province
    {"prov_power", 0xA0}, {"prov_church", 0xA4}, {"prov_wealth", 0xA8}, {"prov_order", 0xB0},
    // Revolt
    {"revolt", 0x100}, {"troops", 0xD4}, {"nobles", 0x108}, {"clergy", 0x10C}, {"common_folk", 0x104},
    // Tags
    {"heir", 0x2C}, {"plot_brother", 0x80}, {"plot_sister", 0x84}
};

void IPCHandler::SendMsg(const std::string& json) {
    std::lock_guard<std::mutex> lock(pipeMutex);
    if (hPipe != INVALID_HANDLE_VALUE) {
        OVERLAPPED olWrite = {0};
        olWrite.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
        DWORD written;
        bool ok = WriteFile(hPipe, json.c_str(), (DWORD)json.size(), &written, &olWrite);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            GetOverlappedResult(hPipe, &olWrite, &written, TRUE);
        }
        if (olWrite.hEvent) {
            CloseHandle(olWrite.hEvent);
        }
    }
}

void IPCHandler::ProcessCommand(const std::string& json) {
    std::string action = JsonGetStr(json, "action");
    if (action != "get_stats") { // don't spam get_stats logs
        std::cout << "[IPC] Command: " << action << "\n";
    }

    // ── Unload ──────────────────────────────────────────────
    if (action == "unload") {
        std::cout << "[IPC] Unload requested by Launcher.\n";
        if (hUnloadEvent) SetEvent(hUnloadEvent);
        return;
    }

    // ── Get stats (Polling) ─────────────────────────────────
    if (action == "get_stats") {
        uintptr_t base = g_State.statsPtr.load();
        if (!base) return;

        std::string res = "{\"action\":\"stats_update\"";
        for (const auto& m : g_Mappings) {
            uintptr_t fieldPtr = SafeReadPtr(base + 0x78);
            int val = 0;
            if (fieldPtr) {
                // Read 8 bytes but cast to int (4 bytes).
                val = (int)SafeReadPtr(fieldPtr + m.offset);
            }
            res += ",\"" + std::string(m.name) + "\":" + std::to_string(val);
        }
        
        int relVal = g_State.currentRelation.load();
        if (relVal != -999) {
            res += ",\"relation\":" + std::to_string(relVal);
        }

        res += "}";
        SendMsg(res);
        return;
    }

    // ── Toggle cheats ────────────────────────────────────────
    if (action == "set_cheat") {
        std::string cheat = JsonGetStr(json, "cheat");
        bool        val   = JsonGetBool(json, "value");

        if      (cheat == "freeze_willpower")    g_State.freezeWillpower.store(val);
        else if (cheat == "freeze_deaths")       g_State.freezeDeaths.store(val);
        else if (cheat == "freeze_house_wealth") g_State.freezeHouseWealth.store(val);
        else if (cheat == "freeze_house_rep")    g_State.freezeHouseRep.store(val);
        else if (cheat == "freeze_house_unity")  g_State.freezeHouseUnity.store(val);
        else if (cheat == "max_relation")        g_State.maxRelation.store(val);
        else std::cerr << "[IPC] Unknown cheat: " << cheat << "\n";
        return;
    }

    // ── Directly set a stat value ────────────────────────────
    if (action == "set_stat") {
        uintptr_t base = g_State.statsPtr.load();
        if (!base) { std::cerr << "[IPC] set_stat: no stats ptr yet.\n"; return; }

        std::string stat = JsonGetStr(json, "stat");
        int newVal = std::stoi(JsonGetStr(json, "value"));

        int offset = -1;
        for (const auto& m : g_Mappings) {
            if (stat == m.name) { offset = m.offset; break; }
        }

        if (offset < 0) { std::cerr << "[IPC] Unknown stat: " << stat << "\n"; return; }

        uintptr_t fieldPtr = SafeReadPtr(base + 0x78);
        if (!fieldPtr) return;
        SafeWriteInt(fieldPtr + offset, newVal);
        std::cout << "[IPC] Set " << stat << " = " << newVal << "\n";
        return;
    }

    // ── Directly set relation value ──────────────────────────
    if (action == "set_relation") {
        int newVal = std::stoi(JsonGetStr(json, "value"));
        g_State.spoofRelationValue.store(newVal);
        g_State.currentRelation.store(newVal);
        std::cout << "[IPC] Set spoof relation value to = " << newVal << "\n";
        return;
    }

    std::cerr << "[IPC] Unknown action: " << action << "\n";
}

// ============================================================
// Boilerplate below (identical to template - pipe loop)
// ============================================================
IPCHandler::IPCHandler(const std::wstring& name)
    : pipeName(name), hPipe(INVALID_HANDLE_VALUE), isRunning(false) {
    hStopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
}

IPCHandler::~IPCHandler() {
    StopServer();
    if (hStopEvent) CloseHandle(hStopEvent);
}

void IPCHandler::StartServer() {
    isRunning = true;
    ResetEvent(hStopEvent);
    serverThread = std::thread(&IPCHandler::PipeLoop, this);
}

void IPCHandler::StopServer() {
    if (!isRunning) return;
    isRunning = false;
    SetEvent(hStopEvent);
    if (serverThread.joinable()) serverThread.join();
    std::lock_guard<std::mutex> lock(pipeMutex);
    if (hPipe != INVALID_HANDLE_VALUE) { CloseHandle(hPipe); hPipe = INVALID_HANDLE_VALUE; }
}

void IPCHandler::PipeLoop() {
    while (isRunning) {
        hPipe = CreateNamedPipeW(pipeName.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
            1, 1024*64, 1024*64, 0, NULL);

        if (hPipe == INVALID_HANDLE_VALUE) { Sleep(100); continue; }

        OVERLAPPED olConnect = {0};
        olConnect.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
        bool connected = ConnectNamedPipe(hPipe, &olConnect)
                         ? true : (GetLastError() == ERROR_PIPE_CONNECTED);

        if (!connected && GetLastError() == ERROR_IO_PENDING) {
            HANDLE wh[2] = { olConnect.hEvent, hStopEvent };
            if (WaitForMultipleObjects(2, wh, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
                CancelIo(hPipe); DWORD d; GetOverlappedResult(hPipe, &olConnect, &d, TRUE);
                CloseHandle(olConnect.hEvent); break;
            }
            DWORD dw; connected = GetOverlappedResult(hPipe, &olConnect, &dw, FALSE);
        }
        CloseHandle(olConnect.hEvent);

        if (connected && isRunning) {
            std::cout << "[IPC] Launcher connected!\n";
            std::vector<char> buf(4096);
            DWORD bytesRead;
            OVERLAPPED olRead = {0};
            olRead.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);

            while (isRunning) {
                bool ok = ReadFile(hPipe, buf.data(), (DWORD)buf.size()-1, &bytesRead, &olRead);
                if (!ok && GetLastError() == ERROR_IO_PENDING) {
                    HANDLE wh[2] = { olRead.hEvent, hStopEvent };
                    if (WaitForMultipleObjects(2, wh, FALSE, INFINITE) == WAIT_OBJECT_0+1) {
                        CancelIo(hPipe); GetOverlappedResult(hPipe, &olRead, &bytesRead, TRUE); break;
                    }
                    ok = GetOverlappedResult(hPipe, &olRead, &bytesRead, FALSE);
                }
                if (!ok && GetLastError() == ERROR_MORE_DATA) {
                    std::string full(buf.data(), bytesRead);
                    bool dropped = false;
                    do {
                        if (full.size() > MAX_JSON_SIZE) {
                            CancelIo(hPipe); GetOverlappedResult(hPipe,&olRead,&bytesRead,TRUE);
                            dropped = true; break;
                        }
                        ok = ReadFile(hPipe, buf.data(), (DWORD)buf.size()-1, &bytesRead, &olRead);
                        if (!ok && GetLastError() == ERROR_IO_PENDING) {
                            HANDLE wh[2] = { olRead.hEvent, hStopEvent };
                            if (WaitForMultipleObjects(2,wh,FALSE,INFINITE) == WAIT_OBJECT_0+1) {
                                CancelIo(hPipe); GetOverlappedResult(hPipe,&olRead,&bytesRead,TRUE);
                                dropped = true; break;
                            }
                            ok = GetOverlappedResult(hPipe, &olRead, &bytesRead, FALSE);
                        }
                        if (bytesRead > 0) full.append(buf.data(), bytesRead);
                    } while (!ok && GetLastError() == ERROR_MORE_DATA);
                    if (dropped) break;
                    if (full.size() <= MAX_JSON_SIZE) ProcessCommand(full);
                }
                else if (ok && bytesRead > 0) {
                    buf[bytesRead] = '\0';
                    ProcessCommand(std::string(buf.data(), bytesRead));
                }
                else break;
            }
            CloseHandle(olRead.hEvent);
        }

        std::lock_guard<std::mutex> lock(pipeMutex);
        if (hPipe != INVALID_HANDLE_VALUE) {
            DisconnectNamedPipe(hPipe); CloseHandle(hPipe); hPipe = INVALID_HANDLE_VALUE;
        }
    }
}
