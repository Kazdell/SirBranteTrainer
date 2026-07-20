// Small C-style helpers that perform SEH-protected memory accesses.
#include <windows.h>
#include <cstdint>

extern "C" uintptr_t SafeReadPtr(uintptr_t addr) {
	uintptr_t val = 0;
	__try { val = *(uintptr_t*)addr; } __except(EXCEPTION_EXECUTE_HANDLER) { val = 0; }
	return val;
}

extern "C" bool SafeWriteInt(uintptr_t addr, int v) {
	bool ok = true;
	__try { *(int*)addr = v; } __except(EXCEPTION_EXECUTE_HANDLER) { ok = false; }
	return ok;
}
