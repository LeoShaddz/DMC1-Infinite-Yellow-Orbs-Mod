// DMC1 (HD Collection, Steam) - Yellow Orbs infinitas.
// Proxy de dinput8.dll: carrega junto com o dmc1.exe (copie para a pasta do DMC1).
// Mantem o contador de Yellow Orbs no maximo o tempo todo.
// Compile: MSVC x64, DLL (veja main.yml). Arquivo gerado: dinput8.dll (na pasta do jogo).
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>

#pragma comment(lib, "user32.lib")
#pragma comment(linker, "/EXPORT:DirectInput8Create=DirectInput8Create_fwd")

// ---------------------------------------------------------------- proxy do dinput8
typedef HRESULT (WINAPI* DI8Create_t)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
static HMODULE g_realDI = NULL;

extern "C" HRESULT WINAPI DirectInput8Create_fwd(HINSTANCE h, DWORD v, REFIID r, LPVOID* o, LPUNKNOWN u)
{
    if (!g_realDI)
    {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, MAX_PATH);
        strcat_s(path, "\\dinput8.dll");
        g_realDI = LoadLibraryA(path);
    }
    if (!g_realDI) return E_FAIL;
    DI8Create_t fn = (DI8Create_t)GetProcAddress(g_realDI, "DirectInput8Create");
    return fn ? fn(h, v, r, o, u) : E_FAIL;
}

// Log desligado por padrao ([Settings] Log = 1 no .ini); quando ligado, gravado em %TEMP%\DMC1InfiniteYellowOrbs.log
static char g_logPath[MAX_PATH] = "";
static void Log(const char* fmt, ...)
{
    if (!g_logPath[0]) return;
    FILE* f = NULL;
    if (fopen_s(&f, g_logPath, "a") != 0 || !f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "[%02d:%02d:%02d] ", t.wHour, t.wMinute, t.wSecond);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f); fclose(f);
}

// ---------------------------------------------------------------- DMC1
// Estrutura principal do jogo: ponteiro em RVA 0x72B9C0. Yellow Orbs = WORD em +0x2460 (maximo 999).
// (descoberto com a sonda: +1 ao pegar uma orb, -1 ao usar; o codigo de pegar limita em 999 em RVA 0x4EEF47)
static const uint32_t DMC1_RVA_PTR   = 0x72B9C0;
static const uint32_t DMC1_RVA_PICK  = 0x4EEF47;
static const uint32_t DMC1_OFFSET    = 0x2460;
static const uint16_t DMC1_MAX       = 999;

static DWORD WINAPI WorkerDmc1(LPVOID)
{
    uint8_t* base = (uint8_t*)GetModuleHandleA(NULL);
    static const uint8_t sig[] = { 0x66, 0x41, 0xFF, 0x80, 0x60, 0x24, 0x00, 0x00, 0xB8, 0xE7, 0x03, 0x00, 0x00 };
    // O exe da Steam (com DRM) tem o .text CRIPTOGRAFADO no disco; o DRM o descriptografa na memoria so depois de
    // iniciar. Como esta DLL carrega antes disso, espera ate a assinatura aparecer (maximo ~10 min).
    bool ok = false, loggedWait = false;
    for (int i = 0; i < 12000; i++)
    {
        if (memcmp(base + DMC1_RVA_PICK, sig, sizeof(sig)) == 0) { ok = true; break; }
        if (!loggedWait)
        {
            loggedWait = true;
            Log("Codigo ainda nao confere (exe com DRM ainda descriptografando?). Aguardando. bytes em RVA 0x%X: %02X %02X %02X %02X %02X %02X %02X %02X",
                (unsigned)DMC1_RVA_PICK, base[DMC1_RVA_PICK], base[DMC1_RVA_PICK+1], base[DMC1_RVA_PICK+2], base[DMC1_RVA_PICK+3],
                base[DMC1_RVA_PICK+4], base[DMC1_RVA_PICK+5], base[DMC1_RVA_PICK+6], base[DMC1_RVA_PICK+7]);
        }
        Sleep(50);
    }
    if (!ok)
    {
        Log("Assinatura nunca conferiu: este nao e o dmc1.exe esperado. Mod desativado. bytes em RVA 0x%X: %02X %02X %02X %02X",
            (unsigned)DMC1_RVA_PICK, base[DMC1_RVA_PICK], base[DMC1_RVA_PICK+1], base[DMC1_RVA_PICK+2], base[DMC1_RVA_PICK+3]);
        return 0;
    }
    if (loggedWait) Log("Codigo descriptografado e conferido.");
    uint8_t** gGame = (uint8_t**)(base + DMC1_RVA_PTR);
    Log("DMC1 ok. ponteiro do jogo em %p", gGame);
    bool logged = false;
    for (;;)
    {
        uint8_t* p = *gGame;
        if (p)
        {
            volatile uint16_t* cnt = (volatile uint16_t*)(p + DMC1_OFFSET);
            if (*cnt != DMC1_MAX)
            {
                *cnt = DMC1_MAX;
                if (!logged) { Log("Yellow Orbs definidas para %d", (int)DMC1_MAX); logged = true; }
            }
        }
        Sleep(1);
    }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(h);
        char exe[MAX_PATH];
        GetModuleFileNameA(NULL, exe, MAX_PATH);
        char self[MAX_PATH];
        GetModuleFileNameA(h, self, MAX_PATH);
        const char* name = strrchr(exe, '\\');
        name = name ? name + 1 : exe;
        if (_stricmp(name, "dmc1.exe") != 0) return TRUE;     // outro processo: nada a fazer (e nada a gravar)

        char ini[MAX_PATH];
        strcpy_s(ini, self);
        char* dot = strrchr(ini, '.'); if (dot) strcpy_s(dot, 5, ".ini");

        // Log DESLIGADO por padrao: so e gravado com Log = 1 no .ini
        if (GetPrivateProfileIntA("Settings", "Log", 0, ini) != 0)
        {
            char tmp[MAX_PATH];
            DWORD n = GetTempPathA(MAX_PATH, tmp);
            if (n > 0 && n < MAX_PATH - 40)
            {
                strcpy_s(g_logPath, tmp);
                strcat_s(g_logPath, "DMC1InfiniteYellowOrbs.log");
                FILE* f = NULL;
                if (fopen_s(&f, g_logPath, "w") == 0 && f) fclose(f);   // recriado a cada abertura do jogo
            }
        }
        Log("==== carregado ====");
        Log("processo: %s", exe);
        Log("mod: %s", self);
        DWORD attr = GetFileAttributesA(ini);
        Log("ini: %s (%s)", ini, attr == INVALID_FILE_ATTRIBUTES ? "NAO encontrado, usando padroes" : "ok");
        if (GetPrivateProfileIntA("Settings", "Enabled", 1, ini) == 0)
        {
            Log("Enabled = 0: mod desligado.");
            return TRUE;
        }
        CreateThread(NULL, 0, WorkerDmc1, NULL, 0, NULL);
    }
    return TRUE;
}
