#include "TextureUtils.hpp"

#include <filesystem>
#include <string>

#include "GraphicsSettings.hpp"

Texture2D LoadPackedAlbedoRoughness(const char *albedoRel, const char *roughRel,
                                    int filterMode) {
  const std::string albedoPath = ResolveProjectPath(albedoRel);
  const std::string roughPath = ResolveProjectPath(roughRel);
  if (!std::filesystem::exists(albedoPath) ||
      !std::filesystem::exists(roughPath)) {
    return Texture2D{};
  }

  Image albedo = LoadImage(albedoPath.c_str());
  Image rough = LoadImage(roughPath.c_str());
  if (albedo.data == nullptr || rough.data == nullptr ||
      albedo.width != rough.width || albedo.height != rough.height) {
    if (albedo.data) UnloadImage(albedo);
    if (rough.data) UnloadImage(rough);
    return Texture2D{};
  }

  ImageFormat(&albedo, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
  ImageFormat(&rough, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

  auto *aPixels = static_cast<unsigned char *>(albedo.data);
  const auto *rPixels = static_cast<const unsigned char *>(rough.data);
  const int pixelCount = albedo.width * albedo.height;
  for (int i = 0; i < pixelCount; ++i) {
    aPixels[i * 4 + 3] = rPixels[i * 4 + 0];
  }

  Texture2D tex = LoadTextureFromImage(albedo);
  UnloadImage(albedo);
  UnloadImage(rough);

  if (tex.id > 0) {
    GenTextureMipmaps(&tex);
    SetTextureFilter(tex, filterMode);
    SetTextureWrap(tex, TEXTURE_WRAP_REPEAT);
  }
  return tex;
}

Texture2D LoadPbrNormalTexture(const char *normalRel, int filterMode) {
  const std::string normalPath = ResolveProjectPath(normalRel);
  if (!std::filesystem::exists(normalPath)) {
    return Texture2D{};
  }
  Texture2D tex = LoadTexture(normalPath.c_str());
  if (tex.id > 0) {
    GenTextureMipmaps(&tex);
    SetTextureFilter(tex, filterMode);
    SetTextureWrap(tex, TEXTURE_WRAP_REPEAT);
  }
  return tex;
}
