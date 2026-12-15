#pragma once
#include "character.hpp"
#include <QByteArray>
#include <QString>
#include <optional>
namespace jkps {
struct CharacterRecipe {
  QString name="My character";
  Character character;
  bool operator==(const CharacterRecipe&)const=default;
};
QByteArray encode_recipe(const CharacterRecipe&);
std::optional<CharacterRecipe> decode_recipe(const QByteArray&);
std::optional<CharacterRecipe> import_kurocat_palette(const QByteArray&);
struct KeyboardPalette{uint32_t idle,active,ink;};
std::optional<KeyboardPalette> import_kurokb_palette(const QByteArray&);
}
