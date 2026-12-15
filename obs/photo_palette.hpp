#pragma once
#include <QImage>
#include <QByteArray>
#include <optional>
#include <cstdint>
namespace jkps {
struct PhotoPalette{
  uint32_t coat=0,secondary=0;
  bool operator==(const PhotoPalette&)const=default;
};
std::optional<PhotoPalette> photo_palette(const QImage&);
std::optional<PhotoPalette> decode_photo_palette(const QByteArray&);
}
