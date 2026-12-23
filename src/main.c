#include "jar.h"
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspiofilemgr.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "performance.h"

PSP_MODULE_INFO("JoltPSP", 0, 0, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define MAX_GAMES 128
#define GAME_DIR "games"
#define PRINT pspDebugScreenPrintf

static char games[MAX_GAMES][256];
static int gameCount = 0;
static int selected = 0;
static volatile int running = 1;

static int exitCallback(int a, int b, void *c)
{
    running = 0;
    return 0;
}

static int callbackThread(SceSize args, void *argp)
{
    int cb = sceKernelCreateCallback(
        "Exit Callback", exitCallback, NULL
    );

    if (cb >= 0)
        sceKernelRegisterExitCallback(cb);

    sceKernelSleepThreadCB();
    return 0;
}

static void setupCallbacks(void)
{
    int thread = sceKernelCreateThread(
        "Callback Thread",
        callbackThread,
        0x11, 0x1000, 0, NULL
    );

    if (thread >= 0)
        sceKernelStartThread(thread, 0, NULL);
}

static void scanGames(void)
{
    gameCount = 0;
    selected = 0;

    sceIoMkdir(GAME_DIR, 0777);
    sceIoMkdir("saves", 0777);
    sceIoMkdir("config", 0777);

    SceUID dir = sceIoDopen(GAME_DIR);

    if (dir < 0)
        return;

    SceIoDirent entry;

    while (gameCount < MAX_GAMES)
    {
        memset(&entry, 0, sizeof(entry));

        if (sceIoDread(dir, &entry) <= 0)
            break;

        if (FIO_S_ISDIR(entry.d_stat.st_mode))
            continue;

        const char *ext = strrchr(entry.d_name, '.');

        if (ext && strcasecmp(ext, ".jar") == 0)
        {
            snprintf(
                games[gameCount],
                sizeof(games[gameCount]),
                "%s", entry.d_name
            );

            gameCount++;
        }
    }

    sceIoDclose(dir);
}

static void drawMenu(void)
{
    pspDebugScreenClear();

    pspDebugScreenSetTextColor(0xFF55FF55);

    PRINT("==================================================\n");
    PRINT("                  J O L T P S P                   \n");
    PRINT("             Java ME Project v0.2                 \n");
    PRINT("==================================================\n");

    pspDebugScreenSetTextColor(0xFFFFFFFF);

    PRINT(" CPU: %d MHz     BUS: %d MHz\n",
          performance_cpu(),
          performance_bus());

    PRINT(" Free memory: %u KB\n",
          (unsigned int)
          (sceKernelTotalFreeMemSize() / 1024));

    PRINT(" Games detected: %d\n", gameCount);

    PRINT("--------------------------------------------------\n\n");

    if (gameCount == 0)
    {
        PRINT(" No Java games found.\n");
        PRINT(" Place JAR files in the games folder.\n");
    }

    int first = selected >= 12 ? selected - 11 : 0;

    for (int i = first;
         i < gameCount && i < first + 12;
         i++)
    {
        if (i == selected)
        {
            pspDebugScreenSetTextColor(0xFF55FF55);
            PRINT(" > %.48s\n", games[i]);
        }
        else
        {
            pspDebugScreenSetTextColor(0xFFFFFFFF);
            PRINT("   %.48s\n", games[i]);
        }
    }

    pspDebugScreenSetTextColor(0xFFAAAAAA);

    PRINT("\n--------------------------------------------------\n");
    PRINT(" X: Details       Triangle: Refresh\n");
    PRINT(" Square: CPU      Circle: Exit\n");
    PRINT(" D-Pad: Navigate\n\n");

    pspDebugScreenSetTextColor(0xFF00CCFF);
    PRINT(" JAR Engine v0.2 - Runtime pending\n");
}


static const char *displayValue(const char *value)
{
    return value[0] ? value : "Unknown";
}

static void gameDetails(void)
{
    if (gameCount == 0)
        return;

    static JarInfo info;
    char path[512];

    snprintf(path, sizeof(path),
             "%s/%s", GAME_DIR, games[selected]);

    pspDebugScreenClear();
    pspDebugScreenSetTextColor(0xFF55FF55);

    PRINT("\n Inspecting Java archive...\n");

    int result = jarInspect(path, &info);

    pspDebugScreenClear();

    pspDebugScreenSetTextColor(0xFF55FF55);

    PRINT("==================================================\n");
    PRINT("             JOLTPSP v0.2 - JAR ENGINE\n");
    PRINT("==================================================\n\n");

    pspDebugScreenSetTextColor(0xFFFFFFFF);

    PRINT(" File: %.48s\n\n", games[selected]);

    if (result == 0)
    {
        PRINT(" Name:      %.45s\n", displayValue(info.name));
        PRINT(" Vendor:    %.45s\n", displayValue(info.vendor));
        PRINT(" Version:   %.45s\n", displayValue(info.version));
        PRINT(" Profile:   %.45s\n", displayValue(info.profile));
        PRINT(" Config:    %.45s\n\n", displayValue(info.config));

        PRINT(" Main MIDlet class:\n");
        PRINT(" %.55s\n\n", displayValue(info.mainClass));

        PRINT(" Archive entries: %u\n", info.entries);
        PRINT(" Manifest size:   %u bytes\n",
              info.manifestSize);

        pspDebugScreenSetTextColor(0xFF55FF55);

        PRINT("\n Manifest: Loaded successfully\n");
        PRINT(" Manifest CRC: Verified\n");

        if (!info.mainClass[0])
        {
            pspDebugScreenSetTextColor(0xFF00CCFF);
            PRINT(" Warning: MIDlet-1 not identified.\n");
        }
    }
    else
    {
        pspDebugScreenSetTextColor(0xFF5555FF);

        PRINT(" ERROR: %s\n", jarError(result));
        PRINT(" Error code: %d\n", result);
    }

    pspDebugScreenSetTextColor(0xFFAAAAAA);

    PRINT("\n--------------------------------------------------\n");
    PRINT(" Java execution not implemented yet.\n");
    PRINT(" Circle: Return to library\n");

    SceCtrlData pad;

    while (running)
    {
        sceCtrlReadBufferPositive(&pad, 1);

        if (pad.Buttons & PSP_CTRL_CIRCLE)
            break;

        sceDisplayWaitVblankStart();
    }

    while (running)
    {
        sceCtrlReadBufferPositive(&pad, 1);

        if (!(pad.Buttons & PSP_CTRL_CIRCLE))
            break;

        sceDisplayWaitVblankStart();
    }
}

int main(void)
{
    setupCallbacks();

    pspDebugScreenInit();
    pspDebugScreenSetBackColor(0xFF211710);

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    performance_init();

    scanGames();
    drawMenu();

    SceCtrlData pad;
    unsigned int previous = 0;

    while (running)
    {
        sceCtrlReadBufferPositive(&pad, 1);

        unsigned int pressed =
            pad.Buttons & ~previous;

        previous = pad.Buttons;

        if (pressed & PSP_CTRL_UP)
        {
            if (selected > 0)
                selected--;

            drawMenu();
        }

        if (pressed & PSP_CTRL_DOWN)
        {
            if (selected < gameCount - 1)
                selected++;

            drawMenu();
        }

        if (pressed & PSP_CTRL_TRIANGLE)
        {
            scanGames();
            drawMenu();
        }

        if (pressed & PSP_CTRL_SQUARE)
        {
            performance_toggle();
            drawMenu();
        }

        if (pressed & PSP_CTRL_CROSS)
        {
            gameDetails();
            drawMenu();
        }

        if (pressed & PSP_CTRL_CIRCLE)
            running = 0;

        sceDisplayWaitVblankStart();
    }

    sceKernelExitGame();
    return 0;
}
