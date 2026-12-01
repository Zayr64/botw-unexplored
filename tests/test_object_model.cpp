#include <cassert>
#include <string>

#include "ObjectModel.h"

int main()
{
    const char* expectedIcons[] = {
        "romfs:/korokseed.png", "romfs:/shrine.png", "romfs:/dlcshrine.png", "romfs:/location.png",
        "romfs:/hinox.png", "romfs:/talus.png", "romfs:/molduga.png",
        "", "romfs:/chestarmor.png", "romfs:/wall.png", "romfs:/quest.png", "romfs:/tower.png", "romfs:/fairy.png",
        "romfs:/camp.png", "romfs:/lynel.png"
    };
    // The ordinary chests have no legend category: the map does not show them. The special chests have one for their
    // three groups (zayr40). The locations are back in theirs (zayr25), after the Moldugas as in the first releases.
    const int none = ObjectModel::NoLegendButton;
    const int expectedLegendButtons[] = {0, 1, 1, 5, 2, 3, 4, none, 6, 7, 8, 9, 10, 12, 13};
    static_assert(sizeof(expectedIcons) / sizeof(expectedIcons[0]) == static_cast<size_t>(Data::ObjectType::Count), "");

    for (int value = 0; value < static_cast<int>(Data::ObjectType::Count); ++value)
    {
        const Data::ObjectType type = static_cast<Data::ObjectType>(value);
        assert(ObjectModel::IsValidType(type));
        assert(ObjectModel::TryGetMetadata(type) != nullptr);
        const ObjectModel::TypeMetadata& metadata = ObjectModel::GetMetadata(type);
        assert(std::string(metadata.iconPath) == expectedIcons[value]);
        assert(metadata.legendButtonIndex == expectedLegendButtons[value]);
    }
    assert(!ObjectModel::IsValidType(Data::ObjectType::Count));
    assert(ObjectModel::TryGetMetadata(Data::ObjectType::Count) == nullptr);
    return 0;
}
