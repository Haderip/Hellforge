#pragma once

#include <Windows.h>
#include <GL/gl.h>

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace pd2dev {

struct SpriteTexture {
    GLuint texId = 0;
    int width = 0;
    int height = 0;
};

class SpriteLoader {
public:
    void SetGameDirectory(const std::filesystem::path& gameDir);

    // Returns a cached OpenGL texture for data\global\items\<invFile>.dc6, or nullptr if unavailable.
    // Must be called on the OpenGL render thread.
    const SpriteTexture* GetSprite(const std::string& invFile);

    // Releases all uploaded OpenGL textures. Must be called on the OpenGL render thread.
    void Clear();

private:
    bool EnsurePaletteLoaded();
    bool LoadFileBytes(const std::string& virtualPath, std::vector<uint8_t>& outBytes) const;
    bool DecodeDc6Frame0ToRgba(
        const std::vector<uint8_t>& dc6Bytes,
        int& outWidth,
        int& outHeight,
        std::vector<uint8_t>& outRgba) const;

    std::filesystem::path m_gameDir;
    bool m_paletteLoaded = false;
    uint8_t m_paletteRgb[256][3]{};
    std::unordered_map<std::string, SpriteTexture> m_cache;
};

} // namespace pd2dev
