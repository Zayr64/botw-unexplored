#include <fstream>
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <iostream>
#include <iomanip>
#include <stdlib.h>
#include <stdio.h>
#include <vector>
#include <thread>
#include <chrono>
#include <dirent.h>

#include <switch.h>

#include "SavefileIO.h"
#include "Graphics/InitGL.h"
#include "Graphics/Font.h"
#include "Map.h"
#include "MaterialLayer.h"
#include "Accounts.h"
#include "Dialog.h"
#include "Legend.h"
#include "Localization.h"
#include "Log.h"
#include "Measure.h"
#ifdef BOTW_COMPANION
#include "CompendiumSection.h"
#include "ImageViewer.h"
#endif
#include "MapObject.hpp"
#include "Settings.h"
#include "SwitchStyle.h"
#include "ManualProgress.h"
#include "LegacyKorokMigration.h"
#include "Ui.h"

bool openGLInitialized = false;
bool romfsInitialized = false;
bool socketInitialized = false;
int s_nxlinkSock = -1;
bool cleanupComplete = false;
bool preserveFutureSettings = false;

static SettingsIO::Settings GetCurrentSettings()
{
    SettingsIO::Settings settings;
    settings.cameraX = Map::m_CameraPosition.x;
    settings.cameraY = Map::m_CameraPosition.y;
    settings.zoom = Map::m_Zoom;
    settings.legendOpen = Map::m_Legend->m_IsOpen;
    for (int i = 0; i < IconButton::ButtonTypes::Count; ++i)
        settings.visible[SettingsIO::CategoryIndex(i)] = Map::m_Legend->m_Show[i];
    return settings;
}

static bool SaveSettings()
{
    if (preserveFutureSettings)
        return false;
    std::ofstream file("sdmc:/switch/botw-unexplored/settings.txt");
    return file.is_open() && SettingsIO::Save(file, GetCurrentSettings());
}

static bool SaveManualProgress()
{
    if (!ManualProgress::CanPersist())
        return false;
    return ManualProgress::Flush();
}

static void MigrateLegacyKorokProgress()
{
    if (!SavefileIO::GameIsRunning || Map::m_Koroks == nullptr || !ManualProgress::CanPersist())
        return;

    std::ifstream legacyFile("sdmc:/switch/botw-unexplored/koroks.txt");
    if (!legacyFile.is_open())
        return;

    std::vector<bool> legacyFound;
    if (!LegacyKorokMigration::Parse(legacyFile, Data::KoroksCount, legacyFound))
    {
        Log("Ignoring malformed legacy Korok progress file");
        return;
    }

    const ManualProgress::Context context = {SavefileIO::AccountUid1, SavefileIO::AccountUid2, Map::m_LoadMasterMode};
    const ManualProgress::State previousState = ManualProgress::CaptureState();
    for (int i = 0; i < Data::KoroksCount; ++i)
    {
        if (!legacyFound[i])
            continue;
        if (!ManualProgress::IsMarkedFound(context, Data::ObjectType::Korok, Data::Koroks[i].hash) &&
            !ManualProgress::MarkFound(context, Data::ObjectType::Korok, Data::Koroks[i].hash))
        {
            ManualProgress::RestoreState(previousState);
            Log("Failed to prepare legacy Korok progress migration");
            return;
        }
    }

    if (!SaveManualProgress())
    {
        ManualProgress::RestoreState(previousState);
        Log("Failed to migrate legacy Korok progress");
        return;
    }

    for (int i = 0; i < Data::KoroksCount; ++i)
        if (legacyFound[i])
            Map::m_Koroks[i].m_Found = true;

    if (std::remove("sdmc:/switch/botw-unexplored/koroks.txt") == 0)
    {
        Log("Migrated legacy Korok progress");
    }
    else
        Log("Migrated legacy Korok progress but could not remove legacy file");
}

#ifdef BOTW_COMPANION
// The photo full screen and the dialogs about the save are over everything, without sections.
static bool OverTheSections()
{
    return Map::m_ImageViewer->IsOpen() || Map::m_NoSavefileDialog->m_IsOpen || Map::m_GameRunningDialog->m_IsOpen;
}
#endif

static void ApplySettings(const SettingsIO::Settings& settings)
{
    Map::m_CameraPosition.x = std::max(-4250.0f, std::min(4250.0f, settings.cameraX));
    Map::m_CameraPosition.y = std::max(-1750.0f, std::min(2250.0f, settings.cameraY));
    Map::m_CursorPosition = Map::m_CameraPosition;
    Map::m_Zoom = std::max(0.1f, std::min(10.0f, settings.zoom));
    Map::m_Legend->m_IsOpen = settings.legendOpen;
    for (int i = 0; i < IconButton::ButtonTypes::Count; ++i)
        Map::m_Legend->m_Buttons[i]->Click(Map::m_Legend, settings.visible[SettingsIO::CategoryIndex(i)]);
}

static void deinitNxLink()
{
    if (s_nxlinkSock >= 0)
    {
        close(s_nxlinkSock);
        s_nxlinkSock = -1;
    }
}

void cleanUp()
{
    if (cleanupComplete)
        return;
    cleanupComplete = true;

    // Save settings
    if (!SavefileIO::DirectoryExists("sdmc:/switch/botw-unexplored"))
        mkdir("sdmc:/switch/botw-unexplored", 0777);

    if (preserveFutureSettings)
        Log("Preserved future settings file");
    else if (Map::m_Legend != nullptr && SaveSettings())
        Log("Saved settings");
    else
        Log("Failed top open settings file (cleanUp())");

    if (!ManualProgress::CanPersist())
        Log("Preserved future manual progress file");
    else if (SaveManualProgress())
        Log("Saved manual progress");
    else
        Log("Failed to save manual progress");

    Log("SHUTDOWN: map cleanup begin");
    Map::Destroy();
    Log("SHUTDOWN: map cleanup complete");

    // Cleanup
    Log("SHUTDOWN: romfs cleanup begin");
    if (romfsInitialized)
    {
        romfsExit();
        romfsInitialized = false;
    }
    Log("SHUTDOWN: EGL cleanup begin");

    // Deinitialize EGL
    if (openGLInitialized)
    {
        deinitEgl();
        openGLInitialized = false;
    }
    Log("SHUTDOWN: EGL cleanup complete");

    // Deinitialize network
    deinitNxLink();
    if (socketInitialized)
    {
        socketExit();
        socketInitialized = false;
    }
}

int main()
{
    LogInit();
    Measure::Start();
    Log("START: main");

    // To be able to run memory cleanup when the app closes
    if (R_FAILED(appletLockExit()))
        Log("appletLockExit() failed");
    Log("START: applet lock complete");

    // Setup NXLink
    if (R_SUCCEEDED(socketInitializeDefault()))
    {
        socketInitialized = true;
        s_nxlinkSock = nxlinkStdio();
    }
    else
        Log("socketInitializeDefault() failed");
    Log("START: network complete");

    // Init romfs
    if (R_FAILED(romfsInit()))
        Log("romfsInit() failed");
    else
        romfsInitialized = true;
    Log("START: RomFS complete");
    Measure::Step("romfs");

    // Configure our supported input layout: a single player with standard controller styles
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    // OpenGL
    // Initialize EGL on the default window
    openGLInitialized = initEgl(nwindowGetDefault());
    if (!openGLInitialized)
    {
        Log("OpenGL Failed to initialize");
        cleanUp();
        appletUnlockExit();
        return EXIT_FAILURE;
    }
    Log("START: EGL complete");

    // Load OpenGL routines using glad
    gladLoadGL();
    Log("START: GL loader complete");
    Measure::Step("EGL and GL");

    // OpenGL config
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Initialize the default gamepad (which reads handheld mode inputs as well as the first connected controller)
    PadState pad;
    padInitializeDefault(&pad);

#ifdef BOTW_COMPANION
    // The panels of the map start under the header of the sections (the legend lays its cells out when it is made).
    Ui::SetTopInset(CompendiumSection::HeaderHeight());
#endif
    if (!Map::Init())
    {
        Log("START: map initialization failed");
        cleanUp();
        appletUnlockExit();
        return EXIT_FAILURE;
    }
    Map::m_Pad = &pad;
    Measure::Step("map, icons and font");
#ifdef BOTW_COMPANION
    // The single app (26/11): the map is the first section, the Compendium's tabs the others. Their header is on top.
    CompendiumSection::Init(Map::m_Font);
    // It opens on the map (0.2.13, the user: "sempre abra no mapa"); from 0.1.7 to 0.2.12 on the section it was closed
    // on, from sdmc:/switch/botw-companion/settings.txt, which is no longer read nor written.
    int section = 0;
    int cameFrom = 0; // the tab that sent the map somewhere
#endif

    // Load settings if they exist. Legacy settings are immediately rewritten in the versioned format.
    std::ifstream settingsFile("sdmc:/switch/botw-unexplored/settings.txt");
    if (settingsFile.is_open())
    {
        SettingsIO::Settings settings;
        const SettingsIO::LoadResult result = SettingsIO::Load(settingsFile, settings);
        if (result == SettingsIO::LoadResult::Current || result == SettingsIO::LoadResult::Legacy)
        {
            ApplySettings(settings);
            if (result == SettingsIO::LoadResult::Legacy && !SaveSettings())
                Log("Failed to migrate legacy settings");
        }
        else if (result == SettingsIO::LoadResult::FutureVersion)
        {
            preserveFutureSettings = true;
            Log("Settings file uses an unsupported future version");
        }
        else if (result == SettingsIO::LoadResult::Invalid)
            Log("Ignoring invalid settings file");
    }
    else
    {
        Log("Failed to open settings file");
    }

    settingsFile.close();

    std::ifstream manualProgressFile("sdmc:/switch/botw-unexplored/manual_progress.dat");
    if (manualProgressFile.is_open())
    {
        const ManualProgress::LoadResult result = ManualProgress::Load(manualProgressFile);
        if (result == ManualProgress::LoadResult::FutureVersion)
            Log("Manual progress file uses an unsupported future version");
        else if (result == ManualProgress::LoadResult::Invalid)
            Log("Ignoring invalid manual progress file");
    }

    bool hasDoneFirstDraw = false;
    bool hasLoadedSave = false;

    while (appletMainLoop())
    {
        // Scan the gamepad. This should be done once for each frame
        padUpdate(&pad);

        u64 buttonsDown = padGetButtonsDown(&pad);

        if (buttonsDown & HidNpadButton_Plus)
            break;

        if (Map::m_ShouldExit)
            break;

        const glm::vec4& around = SwitchStyle::Background; // around the map
        glClearColor(around.r, around.g, around.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

#ifdef BOTW_COMPANION
        Ui::Tick(); // the toast's clock, on every section
        const bool fullScreen = OverTheSections();
        if (!fullScreen)
        {
            const int before = section;
            section = CompendiumSection::Switch(section, buttonsDown);
            if (section != before)
                Map::ForgetTrip(); // 0.2.17: B on the map goes back to the tab only while coming from it
        }
        // "-" reads everything again: on the map the map does it, and the tabs read when they are shown next.
        if (!fullScreen && (buttonsDown & HidNpadButton_Minus))
        {
            CompendiumSection::Reload(section);
            if (section != 0)
                Map::Sync();
        }
        if (section == 0 || fullScreen)
        {
            Map::Update();
            Map::Render();
        }
        if (!fullScreen)
        {
            glm::vec3 mapDot(0.0f);
            bool mapHasDot = false;
            std::string mapSource, mapSourceBrief;
            if (SavefileIO::LoadedSavefile)
            {
                mapSourceBrief = Map::SourceText(mapDot, mapHasDot, true);
                mapSource = Map::SourceText(mapDot, mapHasDot);
            }
            else if (!hasLoadedSave)
                mapSource = mapSourceBrief = "Reading the save..."; // the first frames
            // The map's toast over a tab too ("-" there, or the first read with the app opened on a tab)
            std::string toast;
            bool toastWarning = false;
            if (section != 0 && Ui::CurrentToast(toast, toastWarning))
                CompendiumSection::Toast(toast, toastWarning);
            CompendiumSection::Frame(section, buttonsDown, padGetButtons(&pad), mapSource, mapSourceBrief, mapDot, mapHasDot);
            // A on a piece of the armor view: to the map, where it is got
            CompendiumSection::ArmorRequest armor;
            if (CompendiumSection::TakeArmorRequest(armor))
            {
                cameFrom = section;
                section = 0;
                Map::ShowArmor(armor.name, armor.picture, armor.points, armor.texts);
            }
            // A on EXP: where the enemy selected is (0.2.17)
            CompendiumSection::BossRequest bosses;
            const bool bossesAsked = CompendiumSection::TakeBossRequest(bosses);
            if (bossesAsked && bosses.bosses.empty())
                Ui::Toast(bosses.none, true);
            else if (bossesAsked)
            {
                std::vector<Map::Boss> list;
                for (const CompendiumSection::BossRequest::Boss& b : bosses.bosses)
                    list.push_back({b.actor, b.name, b.amount, b.picture});
                cameFrom = section;
                section = 0;
                Map::ShowBosses(list, bosses.first);
            }
            // A on a material of the Reserve: to the map, with its places alone (0.2.15)
            CompendiumSection::MaterialRequest material;
            if (CompendiumSection::TakeMaterialRequest(material))
            {
                cameFrom = section;
                section = 0;
                Map::ShowMaterial(material.item, material.name, material.amount, material.picture);
            }
            // Y there: the areas with the most of what is missing (0.2.16)
            std::vector<CompendiumSection::MaterialRequest> missing;
            if (CompendiumSection::TakeAreasRequest(missing))
            {
                std::vector<MaterialLayer::Material> materials;
                for (const CompendiumSection::MaterialRequest& m : missing)
                    materials.push_back({m.item, m.name, m.amount, m.picture});
                cameFrom = section;
                section = 0;
                Map::ShowAreas(materials);
            }
            // B on the map after any of these: back to the tab, where it was (0.2.17)
            if (Map::TakeTripBack())
                section = cameFrom;
        }
#else
        // Update
        Map::Update();

        // // Render
        Map::Render();
#endif

        if (hasDoneFirstDraw && !hasLoadedSave)
        {
            hasLoadedSave = true;
            // With the game running behind the app, its own progress (and mode) is read from memory.
            Measure::Step("first frame");
            const bool loadSucceeded = SavefileIO::LoadGamesave(false, false, true);
            Log("LoadGamesave() status:", loadSucceeded ? "true" : "false");
            Measure::Step("save or game read");
            if (loadSucceeded)
            {
                Map::m_LoadMasterMode = SavefileIO::MasterModeFileLoaded;
                Map::UpdateMapObjects();
                if (SavefileIO::GameIsRunning && !SavefileIO::LiveSynced)
                    Ui::Toast(Localization::Get(Localization::Text::ToastSyncFailed) + ": " +
                              SavefileIO::CurrentState.liveMessage, true);
                MigrateLegacyKorokProgress();
            }
            Measure::Step("map objects");

        }

        eglSwapBuffers(s_display, s_surface);
#ifdef BOTW_COMPANION
        // Not with a dialog about the save that may have opened in this very frame: a tab would read it too.
        CompendiumSection::AfterFrame(OverTheSections() ? 0 : section);
#endif

#ifdef BOTW_DEBUG_GL
        GLenum err;
        while ((err = glGetError()) != GL_NO_ERROR)
            Log("OpenGL error", (int)err);
#endif

        hasDoneFirstDraw = true;
    }

    Measure::Step("exit");
    Log("Exiting...");
#ifdef BOTW_COMPANION
    CompendiumSection::Destroy();
#endif

    cleanUp();

    appletUnlockExit(); // Exit the app

    return EXIT_SUCCESS;
}
