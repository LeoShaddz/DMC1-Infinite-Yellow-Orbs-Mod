// DMC1 (HD Collection, Steam) - Yellow Orbs infinitas.
// Proxy de dinput8.dll: carrega junto com o dmc1.exe e o dmc3.exe (copie para a pasta do jogo).
// As Yellow Orbs infinitas sao so do DMC1; o turbo funciona nos dois.
// Mantem o contador de Yellow Orbs no maximo o tempo todo.
// Turbo (opcional, no DMC1 e no DMC3): segurando RB + X no controle, o X e entregue ao jogo como varios toques seguidos.
// X sozinho continua normal.
// Chain: se existir dinput8_chain.dll na mesma pasta desta DLL, ela e carregada junto e recebe as chamadas de
// DirectInput8Create (a dinput8.dll do sistema so e usada se a chain nao tiver a funcao). Util para usar outro mod
// que tambem se chama dinput8.dll: renomeie o outro para dinput8_chain.dll.
// Compile: MSVC x64, DLL (veja main.yml). Arquivo gerado: dinput8.dll (na pasta do jogo).
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>

#pragma comment(lib, "user32.lib")
#pragma comment(linker, "/EXPORT:DirectInput8Create=DirectInput8Create_fwd")

// ---------------------------------------------------------------- proxy do dinput8 (com chain)
typedef HRESULT (WINAPI* DI8Create_t)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
static HMODULE     g_chain    = NULL;   // <nome desta dll>_chain.dll (opcional)
static HMODULE     g_realDI   = NULL;   // dinput8.dll do sistema
static DI8Create_t g_fnChain  = NULL;
static DI8Create_t g_fnReal   = NULL;
static char        g_chainName[MAX_PATH] = "dinput8_chain.dll";
static char        g_chainPath[MAX_PATH] = "";

static void LoadSystemDI()
{
    if (g_realDI) return;
    char path[MAX_PATH];
    UINT n = GetSystemDirectoryA(path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 16) return;
    strcat_s(path, "\\dinput8.dll");
    g_realDI = LoadLibraryA(path);
    if (g_realDI) g_fnReal = (DI8Create_t)GetProcAddress(g_realDI, "DirectInput8Create");
}

extern "C" HRESULT WINAPI DirectInput8Create_fwd(HINSTANCE h, DWORD v, REFIID r, LPVOID* o, LPUNKNOWN u)
{
    // A chain tem prioridade; a dinput8.dll do sistema so e usada se a chain nao existir ou nao tiver a funcao.
    DI8Create_t fn = g_fnChain;
    if (!fn)
    {
        LoadSystemDI();
        fn = g_fnReal;
    }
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

// ---------------------------------------------------------------- Turbo do X (RB + X)
// O dmc1.exe e o dmc3.exe leem o controle pela XINPUT9_1_0.dll. Trocamos, so na memoria, o ponteiro de XInputGetState na tabela de
// importacao do exe: chamamos a funcao original e, com RB + X segurados, soltamos e apertamos o X em intervalos.
// Estruturas declaradas aqui (mesmo layout do Xinput.h) para nao precisar linkar a xinput.
struct PadState
{
    DWORD dwPacketNumber;
    WORD  wButtons;
    BYTE  bLeftTrigger, bRightTrigger;
    SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY;
};
typedef DWORD (WINAPI* XIGetState_t)(DWORD, PadState*);
static const WORD PAD_RB = 0x0200;
static const WORD PAD_X  = 0x4000;

static XIGetState_t g_fnGetState   = NULL;
static double       g_turboHalfMs  = 500.0 / 15;   // tempo apertado (e tambem solto) em cada toque

static double NowMs()
{
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

static DWORD WINAPI XInputGetState_turbo(DWORD user, PadState* st)
{
    DWORD r = g_fnGetState(user, st);
    if (r != ERROR_SUCCESS || !st || user >= 4) return r;

    static double   start[4]   = { 0 };      // quando RB + X comecou (0 = nao esta segurado)
    static PadState last[4]    = { 0 };      // ultimo estado entregue ao jogo
    static DWORD    packet[4]  = { 0 };
    static bool     logged     = false;

    if ((st->wButtons & (PAD_RB | PAD_X)) == (PAD_RB | PAD_X))
    {
        double now = NowMs();
        if (start[user] == 0) start[user] = now;   // o primeiro toque sai na hora
        if (((long long)((now - start[user]) / g_turboHalfMs)) & 1)
            st->wButtons &= (WORD)~PAD_X;          // metade "solto" (o RB continua apertado)
        if (!logged) { Log("turbo: RB + X detectado no controle %lu", user); logged = true; }
    }
    else
        start[user] = 0;

    // o numero do pacote precisa mudar sempre que o estado entregue mudar
    if (memcmp((const char*)st + sizeof(DWORD), (const char*)&last[user] + sizeof(DWORD), 12) != 0) packet[user]++;
    st->dwPacketNumber = packet[user];
    last[user] = *st;
    return r;
}

// Procura XInputGetState (por nome ou ordinal) nas importacoes de xinput*.dll do exe e troca o ponteiro.
// Pode ser chamada de novo: se ja estiver trocado, nao faz nada. Retorna true se o turbo esta instalado.
static bool InstallTurboHook()
{
    uint8_t* base = (uint8_t*)GetModuleHandleA(NULL);   // o exe do jogo
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return false;

    bool installed = false;
    for (IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + rva); d->Name; d++)
    {
        const char* dll = (const char*)(base + d->Name);
        if (_strnicmp(dll, "xinput", 6) != 0) continue;
        HMODULE mod = GetModuleHandleA(dll);
        FARPROC real = mod ? GetProcAddress(mod, "XInputGetState") : NULL;

        IMAGE_THUNK_DATA* iat = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        IMAGE_THUNK_DATA* names = d->OriginalFirstThunk ? (IMAGE_THUNK_DATA*)(base + d->OriginalFirstThunk) : NULL;
        for (int i = 0; iat[i].u1.Function; i++)
        {
            void** slot = (void**)&iat[i].u1.Function;
            if (*slot == (void*)XInputGetState_turbo) { installed = true; continue; }
            bool match = real && *slot == (void*)real;
            if (!match && names && !IMAGE_SNAP_BY_ORDINAL(names[i].u1.Ordinal))
            {
                IMAGE_IMPORT_BY_NAME* n = (IMAGE_IMPORT_BY_NAME*)(base + names[i].u1.AddressOfData);
                match = strcmp((const char*)n->Name, "XInputGetState") == 0;
            }
            if (!match) continue;

            DWORD old;
            if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) continue;
            g_fnGetState = (XIGetState_t)*slot;    // pode ser a dll do sistema ou outro mod: os dois continuam valendo
            *slot = (void*)XInputGetState_turbo;
            VirtualProtect(slot, sizeof(void*), old, &old);
            Log("turbo: instalado (%s)", dll);
            installed = true;
        }
    }
    return installed;
}

static bool g_orbs  = true;
static bool g_turbo = false;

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
    if (g_turbo && !InstallTurboHook())
        Log("turbo: XInputGetState nao encontrado nas importacoes; vou continuar tentando");
    bool logged = false;
    ULONGLONG nextCheck = 0;
    for (;;)
    {
        uint8_t* p = *gGame;
        if (g_orbs && p)
        {
            volatile uint16_t* cnt = (volatile uint16_t*)(p + DMC1_OFFSET);
            if (*cnt != DMC1_MAX)
            {
                *cnt = DMC1_MAX;
                if (!logged) { Log("Yellow Orbs definidas para %d", (int)DMC1_MAX); logged = true; }
            }
        }
        // reconfere o turbo de vez em quando, caso a tabela de importacao tenha sido reescrita
        if (g_turbo && GetTickCount64() >= nextCheck)
        {
            InstallTurboHook();
            nextCheck = GetTickCount64() + 1000;
        }
        Sleep(g_orbs ? 1 : 200);
    }
}

// DMC3: so o turbo. A tabela de importacao nao e criptografada pelo DRM, entao nao precisa esperar o codigo.
static DWORD WINAPI WorkerDmc3(LPVOID)
{
    bool warned = false;
    for (;;)
    {
        if (!InstallTurboHook() && !warned)
        {
            Log("turbo: XInputGetState nao encontrado nas importacoes; vou continuar tentando");
            warned = true;
        }
        Sleep(1000);   // reconfere caso a tabela de importacao tenha sido reescrita
    }
}

// Procura <nome desta dll>_chain.dll na mesma pasta e carrega (igual ao XINPUT9_1_0_chain.dll do mod do Onimusha).
static void LoadChain(const char* self)
{
    strcpy_s(g_chainPath, self);
    char* slash = strrchr(g_chainPath, '\\');
    if (!slash) { g_chainPath[0] = 0; return; }
    // nome desta dll sem extensao + "_chain.dll"
    char stem[MAX_PATH];
    strcpy_s(stem, slash + 1);
    char* dot = strrchr(stem, '.'); if (dot) *dot = 0;
    sprintf_s(g_chainName, "%s_chain.dll", stem);
    strcpy_s(slash + 1, MAX_PATH - (size_t)(slash + 1 - g_chainPath), g_chainName);
    if (GetFileAttributesA(g_chainPath) == INVALID_FILE_ATTRIBUTES)
    {
        Log("chain: %s nao encontrada (so a dinput8.dll do sistema sera usada)", g_chainName);
        return;
    }
    g_chain = LoadLibraryA(g_chainPath);
    if (!g_chain)
    {
        Log("chain: falha ao carregar %s (erro %lu)", g_chainPath, GetLastError());
        return;
    }
    Log("%s carregado", g_chainName);
    g_fnChain = (DI8Create_t)GetProcAddress(g_chain, "DirectInput8Create");
    if (!g_fnChain) Log("chain: %s nao exporta DirectInput8Create; usando a do sistema", g_chainName);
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
        bool isDmc1 = _stricmp(name, "dmc1.exe") == 0;
        bool isDmc3 = _stricmp(name, "dmc3.exe") == 0;

        char ini[MAX_PATH];
        strcpy_s(ini, self);
        char* dot = strrchr(ini, '.'); if (dot) strcpy_s(dot, 5, ".ini");

        // Log DESLIGADO por padrao: so e gravado com Log = 1 no .ini (e so no dmc1.exe e no dmc3.exe)
        if ((isDmc1 || isDmc3) && GetPrivateProfileIntA("Settings", "Log", 0, ini) != 0)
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

        // A chain e carregada sempre (mesmo com Enabled = 0 ou em outro processo): esta DLL continua sendo um proxy.
        LoadChain(self);

        if (!isDmc1 && !isDmc3) return TRUE;     // outro processo: so encaminha o dinput8 (e nao grava nada)

        DWORD attr = GetFileAttributesA(ini);
        Log("ini: %s (%s)", ini, attr == INVALID_FILE_ATTRIBUTES ? "NAO encontrado, usando padroes" : "ok");
        Log("encadeado: %s | dinput8 do sistema: carregado sob demanda", g_chain ? g_chainName : "(nenhum)");
        g_orbs  = isDmc1 && GetPrivateProfileIntA("Settings", "Enabled", 1, ini) != 0;
        g_turbo = GetPrivateProfileIntA("Settings", "TurboX", 0, ini) != 0;
        int rate = (int)GetPrivateProfileIntA("Settings", "TurboRate", 15, ini);
        if (rate < 1) rate = 1;
        if (rate > 20) rate = 20;                  // acima disso o jogo (60 fps) comeca a perder toques
        g_turboHalfMs = 500.0 / rate;
        Log("orbs infinitas: %s | turbo RB + X: %s (%d toques/s)", g_orbs ? "sim" : "nao", g_turbo ? "sim" : "nao", rate);
        if (!g_orbs && !g_turbo)
        {
            Log("Tudo desligado no .ini (o proxy/chain continua ativo).");
            return TRUE;
        }
        CreateThread(NULL, 0, isDmc1 ? WorkerDmc1 : WorkerDmc3, NULL, 0, NULL);
    }
    return TRUE;
}
