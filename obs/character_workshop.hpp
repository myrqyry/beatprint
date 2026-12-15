#pragma once
#include "character_recipe.hpp"
class QWidget;
namespace jkps {
std::optional<CharacterRecipe> character_workshop(CharacterRecipe initial,QWidget* parent=nullptr,bool standalone=false);
}
