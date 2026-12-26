#include "overlay/SpriteLoader.h"
#include "core/Logger.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace pd2dev {

namespace {

using SFileCloseFileFn = BOOL(__stdcall*)(HANDLE hFile);
using SFileGetFileSizeFn = DWORD(__stdcall*)(HANDLE hFile, LPDWORD lpFileSizeHigh);
using SFileOpenFileExFn = BOOL(__stdcall*)(HANDLE hMpq, LPCSTR szFileName, DWORD dwSearchScope, HANDLE* phFile);
using SFileReadFileFn = BOOL(__stdcall*)(HANDLE hFile, LPVOID lpBuffer, DWORD nToRead, LPDWORD lpRead, LPOVERLAPPED lpOverlapped);

std::string ToLowerAscii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

uint32_t ReadU32(const uint8_t* p) {
    uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

int32_t ReadI32(const uint8_t* p) {
    int32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

} // namespace

void SpriteLoader::SetGameDirectory(const std::filesystem::path& gameDir) {
    m_gameDir = gameDir;
}

bool SpriteLoader::LoadFileBytes(const std::string& virtualPath, std::vector<uint8_t>& outBytes) const {
    outBytes.clear();

    // 1. Try loose file under game directory (-direct mode)
    if (!m_gameDir.empty()) {
        const std::filesystem::path diskPath = m_gameDir / virtualPath;
        std::ifstream f(diskPath, std::ios::binary | std::ios::ate);
        if (f.is_open()) {
            const std::streamoff sz = f.tellg();
            if (sz > 0 && sz < 16 * 1024 * 1024) {
                f.seekg(0, std::ios::beg);
                outBytes.resize(static_cast<std::size_t>(sz));
                if (f.read(reinterpret_cast<char*>(outBytes.data()), sz)) {
                    return true;
                }
                outBytes.clear();
            }
        }
    }

    // 2. Fallback to Storm.dll MPQ lookup (verified ordinals for D2 1.13c / PD2)
    HMODULE storm = ::GetModuleHandleA("Storm.dll");
    if (!storm) {
        return false;
    }

    auto fnOpenEx = reinterpret_cast<SFileOpenFileExFn>(::GetProcAddress(storm, MAKEINTRESOURCEA(268)));
    auto fnGetSize = reinterpret_cast<SFileGetFileSizeFn>(::GetProcAddress(storm, MAKEINTRESOURCEA(265)));
    auto fnRead = reinterpret_cast<SFileReadFileFn>(::GetProcAddress(storm, MAKEINTRESOURCEA(269)));
    auto fnClose = reinterpret_cast<SFileCloseFileFn>(::GetProcAddress(storm, MAKEINTRESOURCEA(253)));
    if (!fnOpenEx || !fnGetSize || !fnRead || !fnClose) {
        return false;
    }

    HANDLE hFile = nullptr;
    if (!fnOpenEx(nullptr, virtualPath.c_str(), 0, &hFile) || !hFile) {
        return false;
    }

    DWORD highSize = 0;
    const DWORD size = fnGetSize(hFile, &highSize);
    bool ok = false;
    if (size > 0 && size != 0xFFFFFFFFu && highSize == 0 && size < 16 * 1024 * 1024) {
        outBytes.resize(size);
        DWORD bytesRead = 0;
        if (fnRead(hFile, outBytes.data(), size, &bytesRead, nullptr) && bytesRead == size) {
            ok = true;
        } else {
            outBytes.clear();
        }
    }
    fnClose(hFile);
    return ok;
}

bool SpriteLoader::EnsurePaletteLoaded() {
    if (m_paletteLoaded) {
        return true;
    }

    std::vector<uint8_t> palBytes;
    if (LoadFileBytes("data\\global\\palette\\Units\\pal.dat", palBytes) && palBytes.size() >= 768) {
        // Units\pal.dat is 256 x BGR
        for (int i = 0; i < 256; ++i) {
            m_paletteRgb[i][0] = palBytes[static_cast<std::size_t>(i * 3 + 2)];
            m_paletteRgb[i][1] = palBytes[static_cast<std::size_t>(i * 3 + 1)];
            m_paletteRgb[i][2] = palBytes[static_cast<std::size_t>(i * 3 + 0)];
        }
        m_paletteLoaded = true;
        Logger::Instance().Info("SpriteLoader: Loaded palette from data\\global\\palette\\Units\\pal.dat.");
        return true;
    }

    if (LoadFileBytes("data\\global\\palette\\ACT1\\Pal.PL2", palBytes) && palBytes.size() >= 1024) {
        // Pal.PL2 starts with 256 x RGBA
        for (int i = 0; i < 256; ++i) {
            m_paletteRgb[i][0] = palBytes[static_cast<std::size_t>(i * 4 + 0)];
            m_paletteRgb[i][1] = palBytes[static_cast<std::size_t>(i * 4 + 1)];
            m_paletteRgb[i][2] = palBytes[static_cast<std::size_t>(i * 4 + 2)];
        }
        m_paletteLoaded = true;
        Logger::Instance().Info("SpriteLoader: Loaded palette from data\\global\\palette\\ACT1\\Pal.PL2.");
        return true;
    }

    // Grayscale fallback so sprites still show silhouettes if palette lookup fails
    for (int i = 0; i < 256; ++i) {
        m_paletteRgb[i][0] = static_cast<uint8_t>(i);
        m_paletteRgb[i][1] = static_cast<uint8_t>(i);
        m_paletteRgb[i][2] = static_cast<uint8_t>(i);
    }
    m_paletteLoaded = true;
    Logger::Instance().Warn("SpriteLoader: Could not load D2 palette; using grayscale fallback.");
    return true;
}

bool SpriteLoader::DecodeDc6Frame0ToRgba(
    const std::vector<uint8_t>& dc6Bytes,
    int& outWidth,
    int& outHeight,
    std::vector<uint8_t>& outRgba) const {
    // DC6 header: 6 x uint32 (version, flags, encoding, termination, directions, framesPerDir) = 24 bytes
    if (dc6Bytes.size() < 24 + 8 + 32) {
        return false;
    }

    const uint32_t version = ReadU32(dc6Bytes.data() + 0);
    const uint32_t directions = ReadU32(dc6Bytes.data() + 16);
    const uint32_t framesPerDir = ReadU32(dc6Bytes.data() + 20);
    if (version != 6 || directions == 0 || framesPerDir == 0) {
        return false;
    }

    const uint32_t framePtr = ReadU32(dc6Bytes.data() + 24);
    if (static_cast<std::size_t>(framePtr) + 32 > dc6Bytes.size()) {
        return false;
    }

    const uint8_t* fh = dc6Bytes.data() + framePtr;
    const uint32_t flip = ReadU32(fh + 0);
    const int32_t width = ReadI32(fh + 4);
    const int32_t height = ReadI32(fh + 8);
    const uint32_t length = ReadU32(fh + 28);
    if (width <= 0 || height <= 0 || width > 512 || height > 512) {
        return false;
    }

    const std::size_t dataStart = static_cast<std::size_t>(framePtr) + 32;
    if (dataStart + length > dc6Bytes.size()) {
        return false;
    }

    outWidth = width;
    outHeight = height;
    outRgba.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0);

    const uint8_t* src = dc6Bytes.data() + dataStart;
    const uint8_t* srcEnd = src + length;

    int x = 0;
    int y = (flip != 0) ? 0 : (height - 1);
    const int dy = (flip != 0) ? 1 : -1;

    while (src < srcEnd) {
        const uint8_t b = *src++;
        if (b == 0x80) {
            // End of scanline
            x = 0;
            y += dy;
            if (y < 0 || y >= height) {
                break;
            }
        } else if (b & 0x80) {
            // Skip transparent pixels
            x += (b & 0x7F);
        } else {
            // Copy b raw palette indices
            for (uint8_t i = 0; i < b && src < srcEnd; ++i) {
                const uint8_t colorIdx = *src++;
                if (x >= 0 && x < width && y >= 0 && y < height) {
                    const std::size_t dstOff =
                        (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                         static_cast<std::size_t>(x)) * 4;
                    outRgba[dstOff + 0] = m_paletteRgb[colorIdx][0];
                    outRgba[dstOff + 1] = m_paletteRgb[colorIdx][1];
                    outRgba[dstOff + 2] = m_paletteRgb[colorIdx][2];
                    outRgba[dstOff + 3] = 255;
                }
                ++x;
            }
        }
    }

    return true;
}

const SpriteTexture* SpriteLoader::GetSprite(const std::string& invFile) {
    if (invFile.empty()) {
        return nullptr;
    }

    const std::string key = ToLowerAscii(invFile);
    const auto it = m_cache.find(key);
    if (it != m_cache.end()) {
        return (it->second.texId != 0) ? &it->second : nullptr;
    }

    SpriteTexture tex{};
    EnsurePaletteLoaded();

    const std::string vpath = "data\\global\\items\\" + invFile + ".dc6";
    std::vector<uint8_t> dc6Bytes;
    if (LoadFileBytes(vpath, dc6Bytes)) {
        int w = 0;
        int h = 0;
        std::vector<uint8_t> rgba;
        if (DecodeDc6Frame0ToRgba(dc6Bytes, w, h, rgba)) {
            GLuint glTex = 0;
            ::glGenTextures(1, &glTex);
            if (glTex != 0) {
                ::glBindTexture(GL_TEXTURE_2D, glTex);
                ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                ::glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                ::glTexImage2D(
                    GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
                ::glBindTexture(GL_TEXTURE_2D, 0);

                tex.texId = glTex;
                tex.width = w;
                tex.height = h;
            }
        }
    }

    auto [insertedIt, _] = m_cache.emplace(key, tex);
    return (insertedIt->second.texId != 0) ? &insertedIt->second : nullptr;
}

void SpriteLoader::Clear() {
    for (auto& [_, tex] : m_cache) {
        if (tex.texId != 0) {
            ::glDeleteTextures(1, &tex.texId);
            tex.texId = 0;
        }
    }
    m_cache.clear();
}

} // namespace pd2dev
