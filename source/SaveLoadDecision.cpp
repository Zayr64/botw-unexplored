#include "SaveLoadDecision.h"

#include <algorithm>

SaveLoadDecision::Outcome SaveLoadDecision::Resolve(MountStatus mountStatus, bool requestedMasterMode, bool parseSucceeded)
{
    Outcome outcome;
    if (mountStatus == MountStatus::Success || mountStatus == MountStatus::SaveInaccessible)
    {
        outcome.success = parseSucceeded;
        outcome.loadedSavefile = parseSucceeded;
        outcome.masterModeLoaded = parseSucceeded && requestedMasterMode;
        outcome.showGameRunningDialog = mountStatus == MountStatus::SaveInaccessible && !parseSucceeded;
    }
    return outcome;
}

SaveLoadDecision::ProfilePickerStatus SaveLoadDecision::ResolveProfilePicker(bool transportSucceeded,
                                                                               bool validUid)
{
    if (!transportSucceeded)
        return ProfilePickerStatus::Error;
    return validUid ? ProfilePickerStatus::Selected : ProfilePickerStatus::NotSelected;
}

int SaveLoadDecision::PickMostRecentSlot(std::vector<SlotCandidate>& slots,
                                         const std::function<uint32_t(int)>& playtime, SlotRule* rule)
{
    const auto read = [&playtime](SlotCandidate& candidate)
    {
        if (!candidate.read)
            candidate.playtime = playtime(candidate.slot);
        candidate.read = true;
        return candidate.playtime;
    };
    // The dated slots, newest first (the same time: the higher slot first, as the playtime ties are broken).
    std::vector<SlotCandidate*> dated;
    for (SlotCandidate& candidate : slots)
        if (candidate.timestamp != 0)
            dated.push_back(&candidate);
    std::sort(dated.begin(), dated.end(), [](const SlotCandidate* a, const SlotCandidate* b)
              { return a->timestamp != b->timestamp ? a->timestamp > b->timestamp : a->slot > b->slot; });
    SlotCandidate* best = nullptr;
    for (size_t i = 0; i < dated.size() && best == nullptr; ++i)
    {
        if (read(*dated[i]) == 0)
            continue;
        best = dated[i];
        for (size_t j = i + 1; j < dated.size() && dated[j]->timestamp == best->timestamp; ++j)
            if (read(*dated[j]) > best->playtime)
                best = dated[j];
    }
    if (rule)
        *rule = SlotRule::ByDate;
    if (best == nullptr)
    {
        for (SlotCandidate& candidate : slots)
            if (candidate.timestamp == 0 && read(candidate) != 0 && (best == nullptr || candidate.playtime >= best->playtime))
                best = &candidate;
        if (rule)
            *rule = best ? SlotRule::ByPlaytime : SlotRule::None;
    }
    return best ? best->slot : -1;
}
