#!/usr/bin/env bash
set -euo pipefail
# Checks that need files from the game or a real save (never in the repository): listed at the end when not given.
optional=(
    "DDS_FILE: a DDS of the map read too (test_dds)"
    "HERO_PATH_DIR: the tracker folder of a real save (test_hero_path)"
    "QUESTS_FILE: the quests.txt from the game's files (test_quest_map)"
    "QUESTS_SAVE: the quests of a real save, with QUESTS_FILE (test_quest_map)"
    "COOK_DATA: the cook-data.txt from the game's files (test_cook)"
    "COOK_CASES: dishes read from the game's screen, with COOK_DATA (test_cook)"
    "LIVE_SAVE: a real game_data.sav (test_live_save)"
)
list_skipped() {
    local status=$? entry name missing=()
    ((status == 0)) || return 0
    for entry in "${optional[@]}"; do
        name="${entry%%:*}"
        [[ -n "${!name:-}" ]] || missing+=("$entry")
    done
    echo "Host tests passed."
    if ((${#missing[@]})); then
        echo "Skipped, not set:"
        printf '  %s\n' "${missing[@]}"
    fi
}
trap list_skipped EXIT
compiler="${CXX:-g++}"
sanitizers=()
if [[ "${SANITIZE:-0}" == "1" ]]; then
    sanitizers=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_settings.cpp source/Settings.cpp source/Utf8.cpp -o /tmp/test_settings
/tmp/test_settings
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_manual_progress.cpp source/ManualProgress.cpp -o /tmp/test_manual_progress
/tmp/test_manual_progress
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_legacy_korok_migration.cpp source/LegacyKorokMigration.cpp -o /tmp/test_legacy_korok_migration
/tmp/test_legacy_korok_migration
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_object_model.cpp source/ObjectModel.cpp -o /tmp/test_object_model
/tmp/test_object_model
# SAVE_FOLDER: a real BotW save folder (0/ to 5/ with game_data.sav and caption.sav) to check too; CUT_SAVE: a copy of a
# game_data.sav cut short (never in the repository, either).
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_save_load_decision.cpp source/SaveLoadDecision.cpp source/SaveParser.cpp -o /tmp/test_save_load_decision
/tmp/test_save_load_decision
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_save_parser.cpp source/SaveParser.cpp -o /tmp/test_save_parser
/tmp/test_save_parser
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_mode_change_decision.cpp source/ModeChangeDecision.cpp -o /tmp/test_mode_change_decision
/tmp/test_mode_change_decision
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_navigation.cpp source/Navigation.cpp -o /tmp/test_navigation
/tmp/test_navigation
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_localization.cpp source/Localization.cpp -o /tmp/test_localization
/tmp/test_localization
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_image_viewer_layout.cpp source/ImageViewerLayout.cpp -o /tmp/test_image_viewer_layout
/tmp/test_image_viewer_layout
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_map_completion.cpp source/MapCompletion.cpp -o /tmp/test_map_completion
/tmp/test_map_completion
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_map_hd_grid.cpp source/MapHdGrid.cpp -o /tmp/test_map_hd_grid
/tmp/test_map_hd_grid
# DDS_FILE: a DDS made by tools/map_dds.cpp to read too (romfs/map-lowres.dds or a chunk of map-hd/).
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_dds.cpp source/Dds.cpp -o /tmp/test_dds
/tmp/test_dds ${DDS_FILE:+"$DDS_FILE"}
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_icon_scale.cpp source/IconScale.cpp -o /tmp/test_icon_scale
/tmp/test_icon_scale
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_rounded_outline.cpp -o /tmp/test_rounded_outline
/tmp/test_rounded_outline
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_hero_path.cpp source/HeroPath.cpp -o /tmp/test_hero_path
# HERO_PATH_DIR: the tracker folder of a real save, to check too (never in the repository).
/tmp/test_hero_path ${HERO_PATH_DIR:+"$HERO_PATH_DIR"}
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_image_override.cpp source/ImageOverride.cpp -o /tmp/test_image_override
/tmp/test_image_override
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_shrine_flags.cpp source/ShrineFlags.cpp -o /tmp/test_shrine_flags
/tmp/test_shrine_flags
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource -Itests tests/test_live_game_data.cpp source/LiveGameData.cpp -o /tmp/test_live_game_data
/tmp/test_live_game_data
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource -Itests tests/test_live_extras.cpp source/LiveGameData.cpp -o /tmp/test_live_extras
/tmp/test_live_extras
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_blood_moon.cpp source/BloodMoon.cpp source/ShrineFlags.cpp -o /tmp/test_blood_moon
/tmp/test_blood_moon
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_shrine_texts.cpp source/ShrineTexts.cpp -o /tmp/test_shrine_texts
/tmp/test_shrine_texts
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -DBOTW_COMPANION -Isource tests/test_picture_font.cpp source/PictureFont.cpp -o /tmp/test_picture_font
/tmp/test_picture_font
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_boss_types.cpp source/BossTypesData.cpp -o /tmp/test_boss_types
/tmp/test_boss_types
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_hinox_weapons.cpp source/HinoxWeaponsData.cpp source/BossTypesData.cpp -o /tmp/test_hinox_weapons
/tmp/test_hinox_weapons
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_material_places.cpp source/MaterialPlaces.cpp source/MaterialPlacesData.cpp -o /tmp/test_material_places
/tmp/test_material_places
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_material_areas.cpp source/MaterialAreas.cpp source/MaterialPlaces.cpp source/MaterialPlacesData.cpp -o /tmp/test_material_areas
/tmp/test_material_areas
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_hidden_shrines.cpp source/HiddenShrineData.cpp source/QuestMap.cpp source/ProgressData.cpp source/ShrineFlags.cpp -o /tmp/test_hidden_shrines
/tmp/test_hidden_shrines
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_enemy_places.cpp source/EnemyPlacesData.cpp source/LynelData.cpp source/ShrineFlags.cpp -o /tmp/test_enemy_places
/tmp/test_enemy_places
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_lynels.cpp source/LynelData.cpp source/ShrineFlags.cpp -o /tmp/test_lynels
/tmp/test_lynels
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_chests.cpp source/ChestData.cpp source/ChestOwnedData.cpp source/ChestNotesData.cpp source/ChestActorData.cpp -o /tmp/test_chests
/tmp/test_chests
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_shrine_chests.cpp source/ShrineChests.cpp source/ShrineChestData.cpp -o /tmp/test_shrine_chests
/tmp/test_shrine_chests
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_location_state.cpp source/LocationState.cpp source/ShrineFlags.cpp -o /tmp/test_location_state
/tmp/test_location_state
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_walls.cpp source/WallData.cpp -o /tmp/test_walls
/tmp/test_walls
# QUESTS_FILE: a quests.txt made by tools/gen_quests.py (from the game's files, never in the repository).
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_quest_map.cpp source/QuestMap.cpp source/ProgressData.cpp -o /tmp/test_quest_map
/tmp/test_quest_map
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Isource tests/test_progress.cpp source/Progress.cpp source/ProgressData.cpp source/ShrineFlags.cpp -o /tmp/test_progress
/tmp/test_progress
python3 tests/test_data_mapping.py
# The hidden level of the cooking app (EXP tab): the most kills each enemy can count, with a made-up save.
"$compiler" -std=c++14 -Wall -Wextra -pedantic -ffp-contract=off "${sanitizers[@]}" -Icompendium/source compendium/tests/test_level.cpp compendium/source/Level.cpp compendium/source/CookData.cpp compendium/source/SaveFile.cpp -o /tmp/test_level
/tmp/test_level
# The armor view of the Reserve (Armor.h), with made-up data.
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Icompendium/source compendium/tests/test_armor.cpp compendium/source/Armor.cpp compendium/source/Reserve.cpp compendium/source/CookData.cpp compendium/source/SaveFile.cpp -o /tmp/test_armor
/tmp/test_armor
# The Reserve (what to hold back for armor, the Ancient Oven and quests), on made-up-cook-data.txt and a save made in the test.
"$compiler" -std=c++14 -Wall -Wextra -pedantic "${sanitizers[@]}" -Icompendium/source compendium/tests/test_reserve.cpp compendium/source/Reserve.cpp compendium/source/CookData.cpp compendium/source/SaveFile.cpp -o /tmp/test_reserve
/tmp/test_reserve compendium/tests/made-up-cook-data.txt
# The Dishes search and the Sell plan on a small made-up cook-data.txt (no game files), against values worked out by hand.
"$compiler" -std=c++14 -Wall -Wextra -pedantic -ffp-contract=off "${sanitizers[@]}" -Icompendium/source compendium/tests/test_search_sale.cpp compendium/source/Cook.cpp compendium/source/CookData.cpp compendium/source/Search.cpp compendium/source/Sale.cpp -o /tmp/test_search_sale
/tmp/test_search_sale compendium/tests/made-up-cook-data.txt
# The dishes never made, on the same made-up file; with COOK_DATA and LIVE_SAVE, on the real ones too.
"$compiler" -std=c++14 -Wall -Wextra -pedantic -ffp-contract=off "${sanitizers[@]}" -Icompendium/source compendium/tests/test_new_dishes.cpp compendium/source/NewDishes.cpp compendium/source/Cook.cpp compendium/source/CookData.cpp compendium/source/SaveFile.cpp compendium/source/Search.cpp -o /tmp/test_new_dishes
if [[ -n "${COOK_DATA:-}" && -n "${LIVE_SAVE:-}" ]]; then
  /tmp/test_new_dishes compendium/tests/made-up-cook-data.txt "$COOK_DATA" "$LIVE_SAVE"
else
  /tmp/test_new_dishes compendium/tests/made-up-cook-data.txt
fi
# Cooking app: needs cook-data.txt, made from the game's files (compendium/tools/gen_cook_data.py), so it is skipped
# without COOK_DATA. COOK_CASES: dishes read from the game's screen (compendium/tests/savage13_cases.py).
"$compiler" -std=c++14 -Wall -Wextra -pedantic -ffp-contract=off "${sanitizers[@]}" -Icompendium/source compendium/tests/test_cook.cpp compendium/source/Cook.cpp compendium/source/CookData.cpp compendium/source/SaveFile.cpp compendium/source/Search.cpp compendium/source/Sale.cpp compendium/source/Level.cpp -o /tmp/test_cook
/tmp/test_cook ${COOK_DATA:+"$COOK_DATA"} ${COOK_CASES:+"$COOK_CASES"}
"$compiler" -std=c++14 -Wall -Wextra -pedantic -ffp-contract=off "${sanitizers[@]}" -Icompendium/source -Isource -Itests compendium/tests/test_live_save.cpp compendium/source/LiveSave.cpp compendium/source/SaveFile.cpp compendium/source/CookData.cpp source/LiveGameData.cpp -o /tmp/test_live_save
# LIVE_SAVE: a real game_data.sav to check too (never in the repository).
/tmp/test_live_save ${LIVE_SAVE:+"$LIVE_SAVE"}
