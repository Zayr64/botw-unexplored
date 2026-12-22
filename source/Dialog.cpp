#include "Dialog.h"

#include <algorithm>
#include <string>

#include <switch.h>

#include "Graphics/ShapeBatch.h"
#include "Legend.h"
#include "Map.h"
#include "SavefileIO.h"
#include "SwitchStyle.h"
#include "Ui.h"

namespace
{
    constexpr float TitleScale = 0.60f;
    constexpr float TextScale = 0.42f;
    constexpr float NoteScale = 0.36f;
    constexpr float LineHeight = 28.0f;
}

void Dialog::Open(Reason reason)
{
    m_Reason = reason;
    SetOpen(true);
}

void Dialog::SetOpen(bool open)
{
    if (open)
    {
        m_HidLegend = m_HidLegend || Map::m_Legend->m_IsOpen;
        Map::m_Legend->m_IsOpen = false;
        // One at a time
        Dialog* const other = this == Map::m_NoSavefileDialog ? Map::m_GameRunningDialog : Map::m_NoSavefileDialog;
        m_HidLegend = m_HidLegend || other->m_HidLegend;
        other->m_IsOpen = other->m_HidLegend = false;
    }
    else if (m_HidLegend)
    {
        Map::m_Legend->m_IsOpen = true;
        m_HidLegend = false;
    }
    m_IsOpen = open;
}

Localization::Text Dialog::Action() const
{
    return m_Reason == Reason::ProfileError || m_Reason == Reason::GameRunning ? Localization::Text::TryAgain : Localization::Text::ChooseProfile;
}

void Dialog::Update()
{
    if (!(padGetButtonsDown(Map::m_Pad) & HidNpadButton_A))
        return;
    if (SavefileIO::LoadGamesave(false, Action() == Localization::Text::ChooseProfile, true))
    {
        Map::m_LoadMasterMode = SavefileIO::MasterModeFileLoaded;
        Map::UpdateMapObjects();
    }
}

void Dialog::Render()
{
    using T = Localization::Text;
    static const T Titles[] = {T::NoSaveTitle, T::DamagedSaveTitle, T::NoProfileTitle, T::ProfileErrorTitle, T::GameRunningTitle};
    static const T Texts[] = {T::NoSaveText, T::DamagedSaveText, T::NoProfileText, T::ProfileErrorText, T::GameRunningText};
    const int reason = static_cast<int>(m_Reason);
    std::string text = Localization::Get(Texts[reason]);
    // Why the game's memory could not be read
    const std::string note = m_Reason == Reason::GameRunning ? SavefileIO::CurrentState.liveMessage : std::string();
    int lines = 1;
    for (char c : text)
        lines += c == '\n';

    const float height = 40.0f + 34.0f + LineHeight * static_cast<float>(lines + (note.empty() ? 0 : 1)) + 30.0f;
    const float floor = Ui::Bottom() + Ui::FooterHeight;
    float top = (Ui::Top() + floor + height) * 0.5f;
    ShapeBatch& shapes = Ui::Shapes();
    // Over the map, dimmed to the top: the header is not there
    shapes.AddRect(Ui::Left(), floor + 1.0f, Ui::Right(), 360.0f, glm::vec4(glm::vec3(SwitchStyle::Background), 0.62f));
    constexpr float Half = 330.0f;
    shapes.AddRect(-Half, top - height, Half, top, glm::vec4(glm::vec3(SwitchStyle::MapPanel), 1.0f));
    SwitchStyle::PanelFrame(shapes, -Half, top - height, Half, top, 7.0f);
    Ui::FlushShapes();

    glm::mat4 still(1.0f);
    Map::m_Font.m_ViewMatrix = &still;
    Map::m_Font.BeginBatch();
    top -= 58.0f;
    Ui::Text(SwitchStyle::Title(Map::m_Font, Localization::Get(Titles[reason])), glm::vec2(0.0f, top), TitleScale,
             Ui::Colors::Gold, ALIGN_CENTER);
    top -= 12.0f;
    for (size_t start = 0; start <= text.size();)
    {
        const size_t end = std::min(text.find('\n', start), text.size());
        top -= LineHeight;
        Ui::Text(text.substr(start, end - start), glm::vec2(0.0f, top), TextScale, Ui::Colors::Text, ALIGN_CENTER);
        start = end + 1;
    }
    if (!note.empty())
        Ui::Text("(" + note + ")", glm::vec2(0.0f, top - LineHeight), NoteScale, Ui::Colors::TextDim, ALIGN_CENTER);
    Map::m_Font.RenderBatch();
    Map::m_Font.m_ViewMatrix = &Map::m_ViewMatrix;
}
