#pragma once

#include "raylib.h"

Texture2D LoadPackedAlbedoRoughness(const char *albedoRel, const char *roughRel,
                                    int filterMode);
Texture2D LoadPbrNormalTexture(const char *normalRel, int filterMode);
