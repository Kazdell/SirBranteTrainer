#pragma once
#include <windows.h>
#include <string>
#include <thread>
#include <atomic>
#include <mutex>

class IPCHandler {
private:
    HANDLE hPipe;
    HANDLE hStopEvent;
    std::atomic<bool> isRunning;
    std::thread serverThread;
    std::wstring pipeName;
    std::mutex pipeMutex;

    void PipeLoop();
    void ProcessCommand(const std::string& jsonCommand);
    void SendMsg(const std::string& json);

public:
    IPCHandler(const std::wstring& pipeName);
    ~IPCHandler();

    void StartServer();
    void StopServer();
};
