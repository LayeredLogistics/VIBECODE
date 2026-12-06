#pragma once

namespace sunkpint {
namespace GameDataDefaults {

// Flash-resident default JSON content packs written to littlefs:/game_data/ on first boot.
const char* classesJson();
const char* cardsJson();
const char* monstersJson();
const char* cursesJson();

}  // namespace GameDataDefaults
}  // namespace sunkpint