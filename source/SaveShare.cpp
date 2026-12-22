#include "SaveShare.h"

#include <cstdio>
#include <utility>

namespace
{
    SaveShare::Shared s_Shared;
    uint32_t s_Generation = 0;
}

void SaveShare::Clear()
{
    s_Shared = Shared();
    ++s_Generation;
}

void SaveShare::SetSave(std::vector<uint8_t> bytes, int slot, uint32_t saveTime, const std::string& profile,
                        bool masterMode)
{
    s_Shared = Shared();
    ++s_Generation;
    s_Shared.from = From::Save;
    s_Shared.bytes = std::move(bytes);
    s_Shared.slot = slot;
    s_Shared.saveTime = saveTime;
    s_Shared.profile = profile;
    s_Shared.masterMode = masterMode;
}

void SaveShare::SetLive(std::vector<uint8_t> bytes, const std::string& profile, bool masterMode)
{
    s_Shared = Shared();
    ++s_Generation;
    s_Shared.from = From::Live;
    s_Shared.bytes = std::move(bytes);
    s_Shared.profile = profile;
    s_Shared.masterMode = masterMode;
}

void SaveShare::SetLiveFailed(const std::string& message, const std::string& profile)
{
    s_Shared = Shared();
    ++s_Generation;
    s_Shared.from = From::LiveFailed;
    s_Shared.message = message;
    s_Shared.profile = profile;
}

void SaveShare::SetCopy(std::vector<uint8_t> bytes, int slot, uint32_t saveTime)
{
    s_Shared.copy = std::move(bytes);
    s_Shared.copySlot = slot;
    s_Shared.copyTime = saveTime;
    ++s_Generation;
}

const SaveShare::Shared& SaveShare::Get()
{
    return s_Shared;
}

uint32_t SaveShare::Generation()
{
    return s_Generation;
}

std::string SaveShare::ProfileName(uint64_t uid1, uint64_t uid2)
{
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%llu - %llu", static_cast<unsigned long long>(uid1),
                  static_cast<unsigned long long>(uid2));
    return buffer;
}
