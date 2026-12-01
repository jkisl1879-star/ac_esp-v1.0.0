// AssaultCube 1.3.0.2 (32-bit) - internal DLL.
// ESP: рамки, имена и полоски здоровья рисуются прямо в игре через хук wglSwapBuffers.
// Только для офлайн-игры с ботами.
//
// Клавиши (работают, только когда окно игры активно):
//   F   - включить / выключить ESP
//   F6  - включить / выключить текстовый вывод всех значений в консоль
//   END - выгрузить DLL

#include <windows.h>
#include <GL/gl.h>
#include <cstdio>
#include <cstdint>
#include <cstring>

#include "offsets.h"   // mod:: и ent:: теперь живут здесь

struct Vec3 { float x, y, z; };

static uintptr_t     g_base      = 0;       // адрес ac_client.exe в памяти
static bool          g_espOn     = true;    // ESP включён
static bool          g_dumpOn    = false;   // вывод значений в консоль
static volatile bool g_unloading = false;

// =====================================================================
//  Чтение памяти
// =====================================================================

// Если адрес плохой, вернёт false вместо краша игры.
static bool ReadBytes(uintptr_t addr, void* dst, size_t size)
{
    __try {
        memcpy(dst, reinterpret_cast<const void*>(addr), size);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template<typename T>
static T Read(uintptr_t addr, T fallback = T{})
{
    T value{};
    return ReadBytes(addr, &value, sizeof(T)) ? value : fallback;
}

// =====================================================================
//  3D -> 2D
// =====================================================================

// Превращает точку мира в пиксель экрана. Вернёт false, если точка за спиной.
static bool WorldToScreen(const Vec3& p, const float m[16], int w, int h, float& sx, float& sy)
{
    float clipX = p.x * m[0] + p.y * m[4] + p.z * m[8]  + m[12];
    float clipY = p.x * m[1] + p.y * m[5] + p.z * m[9]  + m[13];
    float clipW = p.x * m[3] + p.y * m[7] + p.z * m[11] + m[15];

    if (clipW < 0.1f) return false;          // позади камеры

    float ndcX = clipX / clipW;              // от -1 до 1
    float ndcY = clipY / clipW;

    sx = (w / 2.0f) * (ndcX + 1.0f);
    sy = (h / 2.0f) * (1.0f - ndcY);         // у экрана Y растёт вниз
    return true;
}

// =====================================================================
//  Рисование через OpenGL
// =====================================================================

static GLuint g_fontBase  = 0;      // номер первого списка с буквами
static int    g_charW     = 7;      // ширина одной буквы в пикселях
static bool   g_fontReady = false;

// Делает 96 списков OpenGL: по одному на символы с кода 32 до 127.
static void InitFont(HDC hdc)
{
    HFONT font = CreateFontA(14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                             FIXED_PITCH | FF_MODERN, "Consolas");
    HGDIOBJ oldFont = SelectObject(hdc, font);

    g_fontBase = glGenLists(96);
    wglUseFontBitmapsA(hdc, 32, 96, g_fontBase);

    SIZE sz{};
    GetTextExtentPoint32A(hdc, "W", 1, &sz);
    if (sz.cx > 0) g_charW = sz.cx;

    SelectObject(hdc, oldFont);
    DeleteObject(font);
    g_fontReady = true;
}

// cx - центр текста по X, baseY - линия, на которой стоят буквы.
static void DrawTextCentered(const char* s, float cx, float baseY)
{
    int len = (int)strlen(s);
    glRasterPos2f(cx - len * g_charW / 2.0f, baseY);
    glListBase(g_fontBase - 32);                 // код 32 это первый список
    glCallLists(len, GL_UNSIGNED_BYTE, s);
}

static void FillRect(float x1, float y1, float x2, float y2, float r, float g, float b, float a)
{
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x1, y1); glVertex2f(x2, y1);
    glVertex2f(x2, y2); glVertex2f(x1, y2);
    glEnd();
}

static void OutlineRect(float x1, float y1, float x2, float y2, float r, float g, float b)
{
    glColor3f(r, g, b);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x1, y1); glVertex2f(x2, y1);
    glVertex2f(x2, y2); glVertex2f(x1, y2);
    glEnd();
}

// ---------- сама функция ESP ----------
static void DrawESP()
{
    // Размер области рисования (то же, что размер окна игры)
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    const int W = vp[2], H = vp[3];
    if (W <= 0 || H <= 0) return;

    float m[16];
    if (!ReadBytes(g_base + mod::matrix, m, sizeof(m))) return;

    const uintptr_t local = Read<uint32_t>(g_base + mod::pPlayerBase);
    if (!local) return;                              // не в матче
    const int localTeam = Read<int>(local + ent::team);

    const int count = Read<int>(g_base + mod::playerCount);
    if (count <= 0 || count > 32) return;

    const uintptr_t list = Read<uint32_t>(g_base + mod::pEntityList);
    if (!list) return;

    // --- подготовка OpenGL: плоский экран в пикселях, без глубины и текстур ---
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0, W, H, 0, -1, 1);                      // (0,0) в левом верхнем углу
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(1.5f);

    for (int i = 0; i < count; i++)
    {
        const uintptr_t e = Read<uint32_t>(list + i * 4);
        if (!e || e == local) continue;              // пустой слот или это ты

        if (Read<int>(e + ent::dead)) continue;
        const int hp = Read<int>(e + ent::health);
        if (hp <= 0) continue;

        const Vec3 head = Read<Vec3>(e + ent::headPos);
        const Vec3 feet = Read<Vec3>(e + ent::feetPos);

        float hx, hy, fx, fy;
        if (!WorldToScreen(head, m, W, H, hx, hy)) continue;
        if (!WorldToScreen(feet, m, W, H, fx, fy)) continue;

        float boxH = fy - hy;
        if (boxH < 4.0f) continue;                   // слишком далеко / что-то не так

        // headPos это высота глаз, макушка чуть выше: поднимаем верх на 10%
        const float top    = hy - boxH * 0.10f;
        const float bottom = fy;
        const float height = bottom - top;
        const float width  = height / 2.0f;
        const float left   = hx - width / 2.0f;
        const float right  = hx + width / 2.0f;

        // Цвет по команде: союзник зелёный, враг красный
        const bool ally = (Read<int>(e + ent::team) == localTeam);
        const float cr = ally ? 0.2f : 1.0f;
        const float cg = ally ? 1.0f : 0.2f;
        const float cb = 0.2f;

        // Рамка: чёрная обводка потолще под цветной
        OutlineRect(left - 1, top - 1, right + 1, bottom + 1, 0.0f, 0.0f, 0.0f);
        OutlineRect(left, top, right, bottom, cr, cg, cb);

        // Полоска здоровья слева: серый фон и заливка снизу вверх
        float frac = hp / 100.0f;
        if (frac > 1.0f) frac = 1.0f;
        FillRect(left - 7, top, left - 4, bottom, 0.0f, 0.0f, 0.0f, 0.6f);
        FillRect(left - 7, bottom - height * frac, left - 4, bottom, 1.0f - frac, frac, 0.0f, 1.0f);

        // Имя над рамкой (только символы 32..126, иначе у нас нет для них букв)
        char name[17] = {};
        ReadBytes(e + ent::name, name, 16);
        for (int k = 0; k < 16; k++)
            if (name[k] != 0 && (name[k] < 32 || name[k] > 126)) name[k] = '?';

        if (g_fontReady) {
            glColor3f(1.0f, 1.0f, 1.0f);
            DrawTextCentered(name, hx, top - 4.0f);

            char buf[32];
            sprintf_s(buf, "%d HP", hp);
            glColor3f(cr, cg, cb);
            DrawTextCentered(buf, hx, bottom + 14.0f);
        }
    }

    // --- вернуть OpenGL как было, чтобы игра не сломалась ---
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
    glPopAttrib();
}

// =====================================================================
//  Хук wglSwapBuffers: вызывается в конце каждого кадра
// =====================================================================

typedef BOOL(WINAPI* SwapBuffers_t)(HDC);
static SwapBuffers_t g_origSwap   = nullptr;   // как вызвать настоящую функцию
static uint8_t*      g_hookTarget = nullptr;   // где мы подменили начало
static uint8_t       g_savedBytes[5];          // исходные 5 байт

static BOOL WINAPI HookedSwapBuffers(HDC hdc)
{
    if (!g_unloading && g_espOn)
    {
        if (!g_fontReady) InitFont(hdc);       // шрифт создаём один раз
        DrawESP();
    }
    return g_origSwap(hdc);                    // кадр показывается как обычно
}

static bool InstallHook()
{
    HMODULE gl = GetModuleHandleA("opengl32.dll");
    if (!gl) return false;

    uint8_t* target = (uint8_t*)GetProcAddress(gl, "wglSwapBuffers");
    if (!target) return false;

    // Ожидаем начало: mov edi,edi / push ebp / mov ebp,esp = ровно 5 байт.
    static const uint8_t prologue[5] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    if (memcmp(target, prologue, 5) != 0) {
        printf("[!] wglSwapBuffers начинается с других байт:");
        for (int i = 0; i < 8; i++) printf(" %02X", target[i]);
        printf("\n");
        return false;
    }

    // Трамплин: сюда копируем 5 исходных байт и после них прыгаем обратно
    // в оригинальную функцию (на 5 байт дальше начала).
    uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return false;
    memcpy(tramp, target, 5);
    tramp[5] = 0xE9;                                              // jmp rel32
    *(int32_t*)(tramp + 6) = (int32_t)((target + 5) - (tramp + 10));

    memcpy(g_savedBytes, target, 5);
    g_origSwap   = (SwapBuffers_t)tramp;
    g_hookTarget = target;

    // В начало настоящей функции пишем: jmp HookedSwapBuffers
    DWORD oldProt;
    VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt);
    target[0] = 0xE9;
    *(int32_t*)(target + 1) = (int32_t)((uint8_t*)HookedSwapBuffers - (target + 5));
    VirtualProtect(target, 5, oldProt, &oldProt);
    FlushInstructionCache(GetCurrentProcess(), target, 5);
    return true;
}

static void RemoveHook()
{
    if (!g_hookTarget) return;
    DWORD oldProt;
    VirtualProtect(g_hookTarget, 5, PAGE_EXECUTE_READWRITE, &oldProt);
    memcpy(g_hookTarget, g_savedBytes, 5);        // вернули исходные байты
    VirtualProtect(g_hookTarget, 5, oldProt, &oldProt);
    FlushInstructionCache(GetCurrentProcess(), g_hookTarget, 5);
    g_hookTarget = nullptr;
}

// =====================================================================
//  Текстовый вывод в консоль (по F6)
// =====================================================================

static void PrintEntity(const char* label, uintptr_t e)
{
    if (!e) { printf("%s: null\n", label); return; }

    char name[17] = {};
    ReadBytes(e + ent::name, name, 16);

    printf("%s @ 0x%08X  name=%s  team=%d  dead=%d\n",
        label, (unsigned)e, name,
        Read<int>(e + ent::team), Read<int>(e + ent::dead));
    printf("    hp=%d armor=%d  kills=%d deaths=%d\n",
        Read<int>(e + ent::health), Read<int>(e + ent::armor),
        Read<int>(e + ent::kills),  Read<int>(e + ent::deaths));
    printf("    pistol=%d assault=%d grenades=%d fire=%d\n",
        Read<int>(e + ent::ammoPistol), Read<int>(e + ent::ammoAssault),
        Read<int>(e + ent::grenades),   (int)Read<unsigned char>(e + ent::fire));
    printf("    head=(%.1f, %.1f, %.1f)  feet=(%.1f, %.1f, %.1f)\n",
        Read<float>(e + ent::headPos),     Read<float>(e + ent::headPos + 4), Read<float>(e + ent::headPos + 8),
        Read<float>(e + ent::feetPos),     Read<float>(e + ent::feetPos + 4), Read<float>(e + ent::feetPos + 8));
    printf("    heading=%.1f pitch=%.1f\n",
        Read<float>(e + ent::viewHeading), Read<float>(e + ent::viewPitch));
}

static void DumpToConsole()
{
    system("cls");
    printf("ac_client.exe base = 0x%08X   ESP: %s\n", (unsigned)g_base, g_espOn ? "ON" : "OFF");
    printf("F = ESP, F6 = этот вывод, END = выгрузить DLL\n\n");

    uintptr_t local = Read<uint32_t>(g_base + mod::pPlayerBase);
    PrintEntity("LOCAL PLAYER", local);

    printf("\nviewFOV     = %.1f\n", Read<float>(g_base + mod::viewFOV));
    int count = Read<int>(g_base + mod::playerCount);
    printf("playerCount = %d\n", count);

    printf("\nmatrix:\n");
    for (int row = 0; row < 4; row++) {
        printf("  ");
        for (int col = 0; col < 4; col++)
            printf("%9.3f ", Read<float>(g_base + mod::matrix + (row * 4 + col) * 4));
        printf("\n");
    }

    uintptr_t list = Read<uint32_t>(g_base + mod::pEntityList);
    printf("\nentityList @ 0x%08X\n", (unsigned)list);

    if (count < 0 || count > 32) count = 0;
    for (int i = 0; i < count; i++) {
        uintptr_t e = Read<uint32_t>(list + i * 4);
        char label[32];
        sprintf_s(label, "ENTITY[%d]", i);
        PrintEntity(label, e);
    }
}

// =====================================================================
//  Главный поток: клавиши и консоль
// =====================================================================

// Клавиши ловим только когда активно окно игры (не браузер, не блокнот)
static bool GameIsForeground()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

static DWORD WINAPI MainThread(LPVOID param)
{
    AllocConsole();
    SetConsoleOutputCP(CP_UTF8);
    FILE* f;
    freopen_s(&f, "CONOUT$", "w", stdout);

    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleA("ac_client.exe"));
    printf("ac_client.exe base = 0x%08X\n", (unsigned)g_base);

    if (InstallHook())
        printf("[OK] хук wglSwapBuffers установлен\n");
    else
        printf("[!] хук не установлен, ESP рисоваться не будет\n");

    printf("F = ESP вкл/выкл, F6 = вывод значений, END = выгрузить DLL\n");
    printf("ESP: %s\n", g_espOn ? "ON" : "OFF");

    bool prevF = false, prevF6 = false, prevEnd = false;
    DWORD lastDump = 0;

    for (;;)
    {
        const bool fg    = GameIsForeground();
        const bool keyF  = fg && (GetAsyncKeyState('F')    & 0x8000);
        const bool keyF6 = fg && (GetAsyncKeyState(VK_F6)  & 0x8000);
        const bool keyEn = fg && (GetAsyncKeyState(VK_END) & 0x8000);

        // реагируем на момент нажатия, а не пока клавиша зажата
        if (keyF && !prevF) {
            g_espOn = !g_espOn;
            if (!g_dumpOn) printf("ESP: %s\n", g_espOn ? "ON" : "OFF");
        }
        if (keyF6 && !prevF6) {
            g_dumpOn = !g_dumpOn;
            if (!g_dumpOn) { system("cls"); printf("ESP: %s\n", g_espOn ? "ON" : "OFF"); }
        }
        if (keyEn && !prevEnd) break;

        prevF = keyF; prevF6 = keyF6; prevEnd = keyEn;

        if (g_dumpOn && GetTickCount() - lastDump >= 500) {
            DumpToConsole();
            lastDump = GetTickCount();
        }
        Sleep(10);
    }

    // --- аккуратная выгрузка ---
    g_unloading = true;
    RemoveHook();
    Sleep(200);                    // даём кадру, который уже внутри хука, закончиться

    if (f) fclose(f);
    FreeConsole();
    FreeLibraryAndExitThread(static_cast<HMODULE>(param), 0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        HANDLE t = CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}