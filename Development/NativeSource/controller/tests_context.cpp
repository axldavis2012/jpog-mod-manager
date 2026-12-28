#define NOMINMAX
#include "vehicle_context.h"
#include <cstdio>
int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    for (int i = 1; i < argc; ++i) {
        HMODULE module = LoadLibraryExW(argv[i], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        if (!module) { printf("FAIL: map game executable, error %lu\n", GetLastError()); return 1; }
        GameContextReader reader;
        bool okay = reader.Initialize(module);
        wprintf(L"%s: %s\n", okay ? L"PASS" : L"FAIL", argv[i]);
        printf("State layout: base=%u child=%u mode=%u\n", reader.baseOffset, reader.childOffset, reader.modeOffset);
        FreeLibrary(module);
        if (!okay) return 1;
    }
    return 0;
}
