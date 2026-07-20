using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;

namespace LauncherUI
{
    /// <summary>
    /// Finds, verifies, and injects SirBranteCore.dll into the target game process.
    /// </summary>
    public static class Injector
    {
        // ── Target constants ────────────────────────────────────────────────
        private const string TARGET_PROCESS_NAME = "The Life and Suffering of Sir Brante";
        private const string TARGET_EXE_NAME     = "The Life and Suffering of Sir Brante.exe";

        // Expected strings inside the main module path — extra safety check
        private static readonly string[] PATH_KEYWORDS = { "Sir Brante", "SirBrante", "brante" };

        // ── Win32 P/Invoke ──────────────────────────────────────────────────
        [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
        [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr VirtualAllocEx(IntPtr hProc, IntPtr addr, uint size, uint allocType, uint protect);
        [DllImport("kernel32.dll", SetLastError=true)] static extern bool   WriteProcessMemory(IntPtr hProc, IntPtr addr, byte[] buf, uint size, out uint written);
        [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr CreateRemoteThread(IntPtr hProc, IntPtr attr, uint stack, IntPtr startAddr, IntPtr param, uint flags, IntPtr tid);
        [DllImport("kernel32.dll")] static extern uint   WaitForSingleObject(IntPtr handle, uint ms);
        [DllImport("kernel32.dll")] static extern bool   GetExitCodeThread(IntPtr handle, out uint exitCode);
        [DllImport("kernel32.dll", SetLastError=true)] static extern bool   VirtualFreeEx(IntPtr hProc, IntPtr addr, uint size, uint freeType);
        [DllImport("kernel32.dll")] static extern bool   CloseHandle(IntPtr handle);
        [DllImport("kernel32.dll")] static extern bool   IsWow64Process(IntPtr hProc, out bool wow64);
        [DllImport("kernel32.dll", CharSet = CharSet.Ansi)]  static extern IntPtr GetProcAddress(IntPtr hModule, string procName);
        [DllImport("kernel32.dll", CharSet = CharSet.Auto)]  static extern IntPtr GetModuleHandle(string lpModuleName);

        private const uint PROCESS_ALL_ACCESS = 0x1F0FFF;
        private const uint MEM_COMMIT         = 0x1000;
        private const uint MEM_RESERVE        = 0x2000;
        private const uint MEM_RELEASE        = 0x8000;
        private const uint PAGE_READWRITE     = 0x04;

        // ── Public result ───────────────────────────────────────────────────
        public enum InjectResult { Ok, ProcessNotFound, VerifyFailed, Not64Bit, DllNotFound, InjectFailed }

        public record InjectStatus(InjectResult Result, string Message, int Pid = 0);

        // ── Main entry: wait for process then inject ────────────────────────
        /// <summary>
        /// Polls for the target process, verifies it, then injects the DLL.
        /// Reports progress via <paramref name="onStatus"/> callback.
        /// </summary>
        public static async Task<InjectStatus> WaitAndInjectAsync(
            string dllPath,
            IProgress<string> onStatus,
            CancellationToken ct)
        {
            // 1. Resolve absolute DLL path
            dllPath = Path.GetFullPath(dllPath);
            if (!File.Exists(dllPath))
                return new InjectStatus(InjectResult.DllNotFound, $"DLL not found: {dllPath}");

            onStatus.Report($"Waiting for {TARGET_EXE_NAME}...");

            // 2. Poll until process appears or cancelled
            Process? target = null;
            while (!ct.IsCancellationRequested)
            {
                target = FindProcess();
                if (target != null) break;
                await Task.Delay(500, ct);
            }
            if (ct.IsCancellationRequested || target == null)
                return new InjectStatus(InjectResult.ProcessNotFound, "Cancelled or process not found.");

            onStatus.Report($"Found PID {target.Id} — verifying...");

            // 3. Verify it's the right process
            var verify = VerifyProcess(target);
            if (verify != null)
                return new InjectStatus(InjectResult.VerifyFailed, verify);

            onStatus.Report($"Verified ✔ — injecting DLL...");

            // 4. Pre-inject MinHook.x64.dll so it's already in the process
            //    when SirBranteCore.dll's import table resolves it
            string minHookPath = Path.Combine(
                AppDomain.CurrentDomain.BaseDirectory, "MinHook.x64.dll");
            if (File.Exists(minHookPath))
            {
                onStatus.Report("Pre-loading MinHook.x64.dll...");
                await Task.Run(() => Inject(target, minHookPath, onStatus, checkExitCode: false));
            }

            // 5. Inject main trainer DLL
            return await Task.Run(() => Inject(target, dllPath, onStatus, checkExitCode: true));
        }

        // ── Find process by name ────────────────────────────────────────────
        private static Process? FindProcess()
        {
            try
            {
                var procs = Process.GetProcessesByName(TARGET_PROCESS_NAME);
                return procs.Length > 0 ? procs[0] : null;
            }
            catch { return null; }
        }

        // ── Verify: returns null if OK, error string if failed ──────────────
        private static string? VerifyProcess(Process proc)
        {
            try
            {
                // Check exe file name
                string exeName = Path.GetFileName(proc.MainModule?.FileName ?? "");
                if (!exeName.Equals(TARGET_EXE_NAME, StringComparison.OrdinalIgnoreCase))
                    return $"Exe name mismatch: expected '{TARGET_EXE_NAME}', got '{exeName}'";

                // Check path contains expected keyword
                string fullPath = proc.MainModule?.FileName ?? "";
                bool pathOk = false;
                foreach (var kw in PATH_KEYWORDS)
                    if (fullPath.Contains(kw, StringComparison.OrdinalIgnoreCase)) { pathOk = true; break; }

                if (!pathOk)
                    return $"Path verification failed: '{fullPath}' does not match any expected keyword.";

                // Check 64-bit (game must be 64-bit to match our DLL)
                if (!IsWow64Process(proc.Handle, out bool isWow64))
                    return "Could not determine process bitness.";
                if (isWow64)
                    return "Process appears to be 32-bit. Our DLL targets x64.";

                return null; // All checks passed
            }
            catch (Exception ex)
            {
                return $"Verification exception: {ex.Message}";
            }
        }

        // ── LoadLibrary injection ───────────────────────────────────────────
        private static InjectStatus Inject(Process proc, string dllPath, IProgress<string> onStatus, bool checkExitCode = true)
        {
            IntPtr hProc   = IntPtr.Zero;
            IntPtr allocMem = IntPtr.Zero;
            IntPtr hThread  = IntPtr.Zero;

            try
            {
                // Open process
                hProc = OpenProcess(PROCESS_ALL_ACCESS, false, proc.Id);
                if (hProc == IntPtr.Zero)
                    return new InjectStatus(InjectResult.InjectFailed, $"OpenProcess failed. Error={Marshal.GetLastWin32Error()}");

                // Allocate memory for DLL path string
                byte[] pathBytes = System.Text.Encoding.Unicode.GetBytes(dllPath + "\0");
                allocMem = VirtualAllocEx(hProc, IntPtr.Zero, (uint)pathBytes.Length, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
                if (allocMem == IntPtr.Zero)
                    return new InjectStatus(InjectResult.InjectFailed, $"VirtualAllocEx failed. Error={Marshal.GetLastWin32Error()}");

                // Write DLL path into target memory
                if (!WriteProcessMemory(hProc, allocMem, pathBytes, (uint)pathBytes.Length, out _))
                    return new InjectStatus(InjectResult.InjectFailed, $"WriteProcessMemory failed. Error={Marshal.GetLastWin32Error()}");

                // Get LoadLibraryW address (same across all 64-bit processes in session)
                IntPtr loadLib = GetProcAddress(GetModuleHandle("kernel32.dll"), "LoadLibraryW");
                if (loadLib == IntPtr.Zero)
                    return new InjectStatus(InjectResult.InjectFailed, "Could not resolve LoadLibraryW.");

                // Create remote thread at LoadLibraryW with DLL path as argument
                hThread = CreateRemoteThread(hProc, IntPtr.Zero, 0, loadLib, allocMem, 0, IntPtr.Zero);
                if (hThread == IntPtr.Zero)
                    return new InjectStatus(InjectResult.InjectFailed, $"CreateRemoteThread failed. Error={Marshal.GetLastWin32Error()}");

                // Wait for LoadLibrary to complete (max 10s)
                WaitForSingleObject(hThread, 10000);

                // GetExitCodeThread = HMODULE returned by LoadLibraryW (0 = failed)
                GetExitCodeThread(hThread, out uint loadResult);
                if (checkExitCode && loadResult == 0)
                    return new InjectStatus(InjectResult.InjectFailed,
                        $"LoadLibraryW returned NULL — DLL missing dependency or wrong arch.\nPath: {dllPath}");

                onStatus.Report("Injection complete ✔");
                return new InjectStatus(InjectResult.Ok, "DLL injected successfully.", proc.Id);
            }
            catch (Exception ex)
            {
                return new InjectStatus(InjectResult.InjectFailed, ex.Message);
            }
            finally
            {
                if (allocMem != IntPtr.Zero) VirtualFreeEx(hProc, allocMem, 0, MEM_RELEASE);
                if (hThread  != IntPtr.Zero) CloseHandle(hThread);
                if (hProc    != IntPtr.Zero) CloseHandle(hProc);
            }
        }
    }
}
