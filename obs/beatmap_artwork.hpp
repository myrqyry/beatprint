#pragma once
#include "tosu.hpp"
#include "artwork_theme.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace jkps {
struct BeatmapArt {
  int width=0,height=0,blur_width=0,blur_height=0;
  std::vector<uint32_t> pixels,blurred;
  uint32_t accent=0xffffffff;
  ArtworkPalette theme;
};
std::shared_ptr<const BeatmapArt> decode_beatmap_art(std::string_view bytes);
std::shared_ptr<const BeatmapArt> fetch_beatmap_art(TelemetryProvider provider,int port);
struct ArtRequest {
  TelemetryProvider provider=TelemetryProvider::Tosu;
  int port=24050;
  std::string key;
  uint64_t continuity=0;
  bool operator==(const ArtRequest&)const=default;
};
class ArtworkWorker {
  struct Impl;
  std::unique_ptr<Impl> impl;
public:
  ArtworkWorker();
  ~ArtworkWorker();
  void configure(ArtRequest request);
  std::shared_ptr<const BeatmapArt> snapshot()const;
};
}
