#pragma once

#include "Localization.h"

// A notice in place of the map while there is no progress to show: what happened, and what A does about it. Until
// 0.2.19 a window with an Exit button, which "+" does everywhere.
class Dialog
{
public:
    enum class Reason
    {
        NoSave,       // the profile has none
        Damaged,      // it has, but it could not be read
        NoProfile,    // the picker was closed without choosing
        ProfileError, // the console did not give the profiles
        GameRunning   // its memory could not be read and there is no copy of the save
    };

    void Open(Reason reason);
    void SetOpen(bool open);
    void Update();
    void Render();
    Localization::Text Action() const; // what A does, for the footer

    bool m_IsOpen = false;

private:
    Reason m_Reason = Reason::NoSave;
    bool m_HidLegend = false; // it was open: it comes back with the progress
};
