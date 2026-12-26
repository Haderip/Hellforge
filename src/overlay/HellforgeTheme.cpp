#include "overlay/HellforgeTheme.h"
#include "core/Logger.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include <stb/stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <vector>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace pd2dev {

namespace {

uint32_t Hash2D(int x, int y) {
    uint32_t n = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    n = (n ^ (n >> 13u)) * 1274126177u;
    return n ^ (n >> 16u);
}

float ValueNoiseTileable(float fx, float fy, int period) {
    const int x0 = ((static_cast<int>(std::floor(fx)) % period) + period) % period;
    const int y0 = ((static_cast<int>(std::floor(fy)) % period) + period) % period;
    const int x1 = (x0 + 1) % period;
    const int y1 = (y0 + 1) % period;

    const float tx = fx - std::floor(fx);
    const float ty = fy - std::floor(fy);
    const float sx = tx * tx * (3.0f - 2.0f * tx);
    const float sy = ty * ty * (3.0f - 2.0f * ty);

    auto h = [](int x, int y) -> float {
        return static_cast<float>(Hash2D(x, y) & 0xFFFFu) / 65535.0f;
    };

    const float n00 = h(x0, y0);
    const float n10 = h(x1, y0);
    const float n01 = h(x0, y1);
    const float n11 = h(x1, y1);
    const float nx0 = n00 + (n10 - n00) * sx;
    const float nx1 = n01 + (n11 - n01) * sx;
    return nx0 + (nx1 - nx0) * sy;
}

void Draw9Slice(
    ImDrawList* draw,
    const UiTexture& tex,
    const ImVec2& minPos,
    const ImVec2& maxPos,
    float dstL,
    float dstT,
    float dstR,
    float dstB,
    float uvL,
    float uvT,
    float uvR,
    float uvB,
    ImU32 tint = IM_COL32_WHITE) {
    if (!draw || tex.texId == 0) {
        return;
    }

    const float w = maxPos.x - minPos.x;
    const float h = maxPos.y - minPos.y;
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }

    // Prevent border overlap on very small rects
    if (dstL + dstR > w) {
        const float s = w / (dstL + dstR);
        dstL *= s;
        dstR *= s;
    }
    if (dstT + dstB > h) {
        const float s = h / (dstT + dstB);
        dstT *= s;
        dstB *= s;
    }

    const float xs[4] = { minPos.x, minPos.x + dstL, maxPos.x - dstR, maxPos.x };
    const float ys[4] = { minPos.y, minPos.y + dstT, maxPos.y - dstB, maxPos.y };
    const float us[4] = { 0.0f, uvL, 1.0f - uvR, 1.0f };
    const float vs[4] = { 0.0f, uvT, 1.0f - uvB, 1.0f };

    const ImTextureID id = static_cast<ImTextureID>(static_cast<std::uintptr_t>(tex.texId));
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (xs[col + 1] <= xs[col] || ys[row + 1] <= ys[row]) {
                continue;
            }
            draw->AddImage(
                id,
                ImVec2(xs[col], ys[row]),
                ImVec2(xs[col + 1], ys[row + 1]),
                ImVec2(us[col], vs[row]),
                ImVec2(us[col + 1], vs[row + 1]),
                tint);
        }
    }
}

void DeleteUiTexture(UiTexture& tex) {
    if (tex.texId != 0) {
        ::glDeleteTextures(1, &tex.texId);
        tex.texId = 0;
    }
    tex.width = 0;
    tex.height = 0;
}

} // namespace

void HellforgeTheme::SetAssetDirectory(const std::filesystem::path& assetsDir) {
    m_assetsDir = assetsDir;
}

void HellforgeTheme::Init(ImGuiIO& io) {
    LoadGothicFonts(io);
    ApplyImGuiColors();
    LoadUiTextures();
    if (m_panelFrame.texId == 0) {
        CreateStoneTextureFallback();
    }
}

void HellforgeTheme::Shutdown() {
    DeleteUiTexture(m_panelFrame);
    DeleteUiTexture(m_bannerHeader);
    DeleteUiTexture(m_btnCrimson);
    DeleteUiTexture(m_btnStone);
    if (m_stoneFallbackTex != 0) {
        ::glDeleteTextures(1, &m_stoneFallbackTex);
        m_stoneFallbackTex = 0;
    }
    m_fontTitle = nullptr;
    m_fontHeader = nullptr;
    m_fontBody = nullptr;
}

bool HellforgeTheme::LoadTextureFromFile(const std::filesystem::path& path, UiTexture& outTex) {
    DeleteUiTexture(outTex);
    if (!std::filesystem::exists(path)) {
        Logger::Instance().Warn("HellforgeTheme: Missing UI texture: " + path.string());
        return false;
    }

    int w = 0;
    int h = 0;
    int channels = 0;
    unsigned char* pixels = stbi_load(path.string().c_str(), &w, &h, &channels, 4);
    if (!pixels || w <= 0 || h <= 0) {
        Logger::Instance().Warn("HellforgeTheme: Failed to decode UI texture: " + path.string());
        if (pixels) stbi_image_free(pixels);
        return false;
    }

    GLuint glTex = 0;
    ::glGenTextures(1, &glTex);
    if (glTex != 0) {
        ::glBindTexture(GL_TEXTURE_2D, glTex);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        ::glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        ::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        ::glBindTexture(GL_TEXTURE_2D, 0);

        outTex.texId = glTex;
        outTex.width = w;
        outTex.height = h;
    }

    stbi_image_free(pixels);
    if (outTex.texId != 0) {
        Logger::Instance().Info("HellforgeTheme: Loaded UI texture " + path.filename().string());
        return true;
    }
    return false;
}

void HellforgeTheme::LoadUiTextures() {
    if (m_assetsDir.empty()) {
        return;
    }
    const std::filesystem::path uiDir = m_assetsDir / "ui";
    LoadTextureFromFile(uiDir / "panel_frame.png", m_panelFrame);
    LoadTextureFromFile(uiDir / "banner_header.png", m_bannerHeader);
    LoadTextureFromFile(uiDir / "button_crimson.png", m_btnCrimson);
    LoadTextureFromFile(uiDir / "button_stone.png", m_btnStone);
}

void HellforgeTheme::LoadGothicFonts(ImGuiIO& io) {
    const char* boldCandidates[] = {
        "C:\\Windows\\Fonts\\palab.ttf",
        "C:\\Windows\\Fonts\\georgiab.ttf",
        "C:\\Windows\\Fonts\\timesbd.ttf",
    };
    const char* regularCandidates[] = {
        "C:\\Windows\\Fonts\\pala.ttf",
        "C:\\Windows\\Fonts\\georgia.ttf",
        "C:\\Windows\\Fonts\\times.ttf",
    };

    const char* boldPath = nullptr;
    for (const char* p : boldCandidates) {
        if (std::filesystem::exists(p)) {
            boldPath = p;
            break;
        }
    }
    const char* regularPath = nullptr;
    for (const char* p : regularCandidates) {
        if (std::filesystem::exists(p)) {
            regularPath = p;
            break;
        }
    }

    if (regularPath) {
        m_fontBody = io.Fonts->AddFontFromFileTTF(regularPath, 15.0f);
    }
    if (boldPath) {
        m_fontHeader = io.Fonts->AddFontFromFileTTF(boldPath, 14.5f);
        m_fontTitle = io.Fonts->AddFontFromFileTTF(boldPath, 22.0f);
    }
    if (m_fontBody) {
        io.FontDefault = m_fontBody;
    }
}

void HellforgeTheme::ApplyImGuiColors() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(26.0f, 14.0f); // clear carved skull border
    style.FramePadding = ImVec2(7.0f, 4.0f);
    style.ItemSpacing = ImVec2(7.0f, 5.0f);
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.WindowRounding = 0.0f;
    style.ChildRounding = 1.0f;
    style.FrameRounding = 1.0f;
    style.GrabRounding = 1.0f;
    style.ScrollbarRounding = 1.0f;
    style.ScrollbarSize = 12.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.90f, 0.85f, 0.73f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.56f, 0.50f, 0.42f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.05f, 0.05f, 0.00f);      // painted by panel_frame.png
    c[ImGuiCol_ChildBg] = ImVec4(0.05f, 0.045f, 0.04f, 0.72f);      // subtle dark inset over stone
    c[ImGuiCol_PopupBg] = ImVec4(0.07f, 0.06f, 0.055f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.48f, 0.37f, 0.22f, 0.90f);
    c[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.65f);
    c[ImGuiCol_FrameBg] = ImVec4(0.06f, 0.055f, 0.048f, 0.92f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.15f, 0.12f, 0.085f, 0.96f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.21f, 0.15f, 0.095f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.08f, 0.06f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.14f, 0.10f, 0.07f, 1.00f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.04f, 0.035f, 0.03f, 0.88f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.32f, 0.25f, 0.16f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.48f, 0.37f, 0.22f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.64f, 0.49f, 0.27f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.95f, 0.74f, 0.34f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.60f, 0.46f, 0.26f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.86f, 0.66f, 0.35f, 1.00f);
    c[ImGuiCol_Button] = ImVec4(0.15f, 0.12f, 0.09f, 0.94f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.26f, 0.19f, 0.12f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.40f, 0.13f, 0.10f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.24f, 0.15f, 0.09f, 0.86f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.38f, 0.20f, 0.12f, 0.92f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.50f, 0.14f, 0.11f, 0.96f);
    c[ImGuiCol_Separator] = ImVec4(0.46f, 0.36f, 0.21f, 0.78f);
    c[ImGuiCol_SeparatorHovered] = ImVec4(0.72f, 0.56f, 0.32f, 0.90f);
    c[ImGuiCol_SeparatorActive] = ImVec4(0.88f, 0.70f, 0.38f, 1.00f);
    c[ImGuiCol_ResizeGrip] = ImVec4(0.54f, 0.42f, 0.24f, 0.55f);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(0.82f, 0.64f, 0.34f, 0.90f);
    c[ImGuiCol_ResizeGripActive] = ImVec4(0.96f, 0.76f, 0.40f, 1.00f);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.11f, 0.09f, 0.07f, 0.92f);
    c[ImGuiCol_TableBorderStrong] = ImVec4(0.42f, 0.33f, 0.20f, 0.88f);
    c[ImGuiCol_TableBorderLight] = ImVec4(0.26f, 0.21f, 0.14f, 0.62f);
    c[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 0.92f, 0.78f, 0.03f);
}

void HellforgeTheme::CreateStoneTextureFallback() {
    if (m_stoneFallbackTex != 0) {
        return;
    }
    constexpr int kSize = 256;
    std::vector<uint8_t> pixels(static_cast<std::size_t>(kSize) * kSize * 4);
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const float fbm = ValueNoiseTileable(x / 32.0f, y / 32.0f, 8) * 0.55f +
                              ValueNoiseTileable(x / 16.0f, y / 16.0f, 16) * 0.30f +
                              ValueNoiseTileable(x / 8.0f, y / 8.0f, 32) * 0.15f;
            const float val = 20.0f + fbm * 26.0f;
            const std::size_t idx = (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) * 4;
            pixels[idx + 0] = static_cast<uint8_t>(val * 1.05f);
            pixels[idx + 1] = static_cast<uint8_t>(val * 0.98f);
            pixels[idx + 2] = static_cast<uint8_t>(val * 0.90f);
            pixels[idx + 3] = 248;
        }
    }
    GLuint tex = 0;
    ::glGenTextures(1, &tex);
    if (tex != 0) {
        ::glBindTexture(GL_TEXTURE_2D, tex);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        ::glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        ::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        ::glBindTexture(GL_TEXTURE_2D, 0);
        m_stoneFallbackTex = tex;
    }
}

void HellforgeTheme::DrawStoneWindowFrame(const char* title, const char* subtitle, bool* pOpen) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (!draw) {
        return;
    }

    const ImVec2 winPos = ImGui::GetWindowPos();
    const ImVec2 winSize = ImGui::GetWindowSize();
    const ImVec2 winMax(winPos.x + winSize.x, winPos.y + winSize.y);

    // 1. 9-slice carved stone/skull/iron panel background
    if (m_panelFrame.texId != 0) {
        // Outer ~13.2% holds the corner skulls + ornate wrought-iron border
        Draw9Slice(
            draw,
            m_panelFrame,
            winPos,
            winMax,
            38.0f, 38.0f, 38.0f, 38.0f,
            0.132f, 0.132f, 0.132f, 0.132f,
            IM_COL32(238, 232, 224, 248));
    } else if (m_stoneFallbackTex != 0) {
        draw->AddImage(
            static_cast<ImTextureID>(static_cast<std::uintptr_t>(m_stoneFallbackTex)),
            winPos,
            winMax,
            ImVec2(0.0f, 0.0f),
            ImVec2(winSize.x / 256.0f, winSize.y / 256.0f),
            IM_COL32(255, 255, 255, 248));
        draw->AddRect(winPos, winMax, IM_COL32(138, 108, 60, 255), 0.0f, 0, 2.0f);
    }

    // 2. Parchment & ruby header crest banner
    const float bannerH = 52.0f;
    const float maxBannerW = winSize.x - 108.0f;
    float bannerW = 340.0f;
    if (m_bannerHeader.texId != 0 && m_bannerHeader.height > 0) {
        const float aspect = static_cast<float>(m_bannerHeader.width) / static_cast<float>(m_bannerHeader.height);
        bannerW = bannerH * aspect;
    }
    if (bannerW > maxBannerW) {
        bannerW = maxBannerW;
    }

    const float bannerX = winPos.x + (winSize.x - bannerW) * 0.5f;
    const float bannerY = winPos.y + 8.0f;
    const ImVec2 bMin(bannerX, bannerY);
    const ImVec2 bMax(bannerX + bannerW, bannerY + bannerH);

    if (bannerW > 120.0f) {
        if (m_bannerHeader.texId != 0) {
            draw->AddImage(
                static_cast<ImTextureID>(static_cast<std::uintptr_t>(m_bannerHeader.texId)),
                bMin,
                bMax,
                ImVec2(0.0f, 0.0f),
                ImVec2(1.0f, 1.0f),
                IM_COL32_WHITE);
        } else {
            draw->AddRectFilled(bMin, bMax, IM_COL32(190, 162, 112, 245), 2.0f);
            draw->AddRect(bMin, bMax, IM_COL32(72, 50, 24, 255), 2.0f, 0, 2.0f);
        }

        // Embossed dark sepia title centered on the parchment
        ImFont* titleFont = m_fontTitle ? m_fontTitle : ImGui::GetFont();
        const float titleFontSize = m_fontTitle ? m_fontTitle->FontSize : 21.0f;
        const ImVec2 tSize = titleFont->CalcTextSizeA(titleFontSize, FLT_MAX, 0.0f, title);
        const ImVec2 tPos(
            bannerX + (bannerW - tSize.x) * 0.5f,
            bannerY + (bannerH - tSize.y) * 0.5f);
        draw->AddText(titleFont, titleFontSize, ImVec2(tPos.x + 1.0f, tPos.y + 1.0f), IM_COL32(252, 236, 198, 175), title);
        draw->AddText(titleFont, titleFontSize, tPos, IM_COL32(42, 22, 10, 255), title);
    }

    // Subtitle underneath the parchment banner
    float divY = bannerY + bannerH + 6.0f;
    if (subtitle && subtitle[0] != '\0') {
        ImFont* subFont = m_fontHeader ? m_fontHeader : ImGui::GetFont();
        const float subFontSize = m_fontHeader ? 12.5f : 12.0f;
        const ImVec2 sSize = subFont->CalcTextSizeA(subFontSize, FLT_MAX, 0.0f, subtitle);
        const ImVec2 sPos(winPos.x + (winSize.x - sSize.x) * 0.5f, bannerY + bannerH + 1.0f);
        draw->AddText(subFont, subFontSize, ImVec2(sPos.x + 1.0f, sPos.y + 1.0f), IM_COL32(0, 0, 0, 230), subtitle);
        draw->AddText(subFont, subFontSize, sPos, IM_COL32(204, 172, 110, 255), subtitle);
        divY = bannerY + bannerH + 19.0f;
    }

    // Subtle bronze divider below header
    draw->AddLine(
        ImVec2(winPos.x + 26.0f, divY),
        ImVec2(winMax.x - 26.0f, divY),
        IM_COL32(138, 108, 60, 200),
        1.2f);

    // Top-right close button nested cleanly inside the right skull corner frame
    if (pOpen) {
        const ImVec2 oldCursor = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(winMax.x - 52.0f, winPos.y + 20.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.32f, 0.08f, 0.07f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.54f, 0.14f, 0.11f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.68f, 0.18f, 0.13f, 1.00f));
        if (ImGui::Button("X##HellforgeClose", ImVec2(22.0f, 22.0f))) {
            *pOpen = false;
        }
        ImGui::PopStyleColor(3);
        ImGui::SetCursorScreenPos(oldCursor);
    }

    ImGui::SetCursorPosY(divY - winPos.y + 8.0f);
}

bool HellforgeTheme::DrawGothicTab(const char* label, bool active, float width) {
    ImGui::PushID(label);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float height = 34.0f;
    const ImVec2 size(width, height);
    const bool clicked = ImGui::InvisibleButton("##gtab", size);
    const bool hovered = ImGui::IsItemHovered();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 maxPos(pos.x + size.x, pos.y + size.y);

    const float styleAlpha = ImGui::GetStyle().Alpha;
    auto scaleAlpha = [styleAlpha](ImU32 col) -> ImU32 {
        const ImU32 a = (col >> IM_COL32_A_SHIFT) & 0xFFu;
        const ImU32 na = static_cast<ImU32>(static_cast<float>(a) * styleAlpha);
        return (col & ~(0xFFu << IM_COL32_A_SHIFT)) | (na << IM_COL32_A_SHIFT);
    };

    const UiTexture& tex = active ? m_btnCrimson : m_btnStone;
    const ImU32 tint = scaleAlpha(active
        ? (hovered ? IM_COL32(255, 240, 225, 255) : IM_COL32_WHITE)
        : (hovered ? IM_COL32(255, 246, 228, 255) : IM_COL32(210, 204, 195, 245)));

    if (tex.texId != 0) {
        Draw9Slice(draw, tex, pos, maxPos, 14.0f, 10.0f, 14.0f, 10.0f, 0.11f, 0.22f, 0.11f, 0.22f, tint);
    } else {
        draw->AddRectFilled(pos, maxPos, scaleAlpha(active ? IM_COL32(105, 22, 18, 245) : IM_COL32(28, 24, 20, 240)), 1.0f);
        draw->AddRect(pos, maxPos, scaleAlpha(active ? IM_COL32(212, 174, 102, 255) : IM_COL32(110, 86, 52, 225)), 1.0f, 0, 1.4f);
    }

    ImFont* font = m_fontHeader ? m_fontHeader : ImGui::GetFont();
    const float fontSize = m_fontHeader ? m_fontHeader->FontSize : 14.0f;
    const ImVec2 tSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
    const ImVec2 tPos(pos.x + (size.x - tSize.x) * 0.5f, pos.y + (size.y - tSize.y) * 0.5f);
    draw->AddText(font, fontSize, ImVec2(tPos.x + 1.0f, tPos.y + 1.0f), scaleAlpha(IM_COL32(0, 0, 0, 240)), label);
    draw->AddText(
        font,
        fontSize,
        tPos,
        scaleAlpha(active ? IM_COL32(255, 240, 202, 255) : (hovered ? IM_COL32(236, 214, 172, 255) : IM_COL32(198, 178, 142, 245))),
        label);

    ImGui::PopID();
    return clicked;
}

bool HellforgeTheme::DrawPrimaryButton(const char* label, const ImVec2& requestedSize) {
    ImGui::PushID(label);
    ImFont* font = m_fontHeader ? m_fontHeader : ImGui::GetFont();
    const float fontSize = m_fontHeader ? m_fontHeader->FontSize : 14.0f;
    const ImVec2 tSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);

    const ImVec2 size(
        (requestedSize.x > 0.0f) ? requestedSize.x : (tSize.x + 36.0f),
        (requestedSize.y > 0.0f) ? requestedSize.y : 30.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##pbtn", size);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 maxPos(pos.x + size.x, pos.y + size.y);
    const float styleAlpha = ImGui::GetStyle().Alpha;
    auto scaleAlpha = [styleAlpha](ImU32 col) -> ImU32 {
        const ImU32 a = (col >> IM_COL32_A_SHIFT) & 0xFFu;
        const ImU32 na = static_cast<ImU32>(static_cast<float>(a) * styleAlpha);
        return (col & ~(0xFFu << IM_COL32_A_SHIFT)) | (na << IM_COL32_A_SHIFT);
    };

    const ImU32 tint = scaleAlpha(held
        ? IM_COL32(215, 195, 185, 255)
        : (hovered ? IM_COL32(255, 242, 224, 255) : IM_COL32(242, 228, 214, 250)));

    if (m_btnCrimson.texId != 0) {
        Draw9Slice(draw, m_btnCrimson, pos, maxPos, 14.0f, 10.0f, 14.0f, 10.0f, 0.11f, 0.22f, 0.11f, 0.22f, tint);
    } else {
        draw->AddRectFilled(pos, maxPos, scaleAlpha(IM_COL32(108, 26, 20, 245)), 1.0f);
        draw->AddRect(pos, maxPos, scaleAlpha(IM_COL32(214, 174, 98, 255)), 1.0f, 0, 1.5f);
    }

    const ImVec2 tPos(pos.x + (size.x - tSize.x) * 0.5f, pos.y + (size.y - tSize.y) * 0.5f);
    draw->AddText(font, fontSize, ImVec2(tPos.x + 1.0f, tPos.y + 1.0f), scaleAlpha(IM_COL32(0, 0, 0, 240)), label);
    draw->AddText(font, fontSize, tPos, scaleAlpha(IM_COL32(255, 238, 198, 255)), label);

    ImGui::PopID();
    return clicked;
}

bool HellforgeTheme::DrawRarityButton(const char* label, const ImVec4& textColor, bool active) {
    ImGui::PushID(label);
    const ImVec2 pad(9.0f, 5.0f);
    const ImVec2 textSize = ImGui::CalcTextSize(label);
    const ImVec2 size(textSize.x + pad.x * 2.0f, textSize.y + pad.y * 2.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##rarity", size);
    const bool hovered = ImGui::IsItemHovered();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 maxPos(pos.x + size.x, pos.y + size.y);

    const float styleAlpha = ImGui::GetStyle().Alpha;
    auto scaleAlpha = [styleAlpha](ImU32 col) -> ImU32 {
        const ImU32 a = (col >> IM_COL32_A_SHIFT) & 0xFFu;
        const ImU32 na = static_cast<ImU32>(static_cast<float>(a) * styleAlpha);
        return (col & ~(0xFFu << IM_COL32_A_SHIFT)) | (na << IM_COL32_A_SHIFT);
    };

    if (m_btnStone.texId != 0) {
        const ImU32 tint = scaleAlpha(active
            ? IM_COL32(255, 238, 200, 255)
            : (hovered ? IM_COL32(235, 224, 205, 245) : IM_COL32(175, 170, 165, 235)));
        Draw9Slice(draw, m_btnStone, pos, maxPos, 8.0f, 6.0f, 8.0f, 6.0f, 0.11f, 0.22f, 0.11f, 0.22f, tint);
        if (active) {
            draw->AddRect(pos, maxPos, scaleAlpha(IM_COL32(232, 192, 108, 255)), 0.0f, 0, 1.5f);
        }
    } else {
        const ImU32 bg = scaleAlpha(active ? IM_COL32(52, 34, 20, 245) : IM_COL32(18, 15, 13, 235));
        draw->AddRectFilled(pos, maxPos, bg, 1.0f);
        draw->AddRect(pos, maxPos, scaleAlpha(active ? IM_COL32(228, 188, 108, 255) : IM_COL32(82, 66, 42, 210)), 1.0f);
    }

    draw->AddText(ImVec2(pos.x + pad.x + 1.0f, pos.y + pad.y + 1.0f), scaleAlpha(IM_COL32(0, 0, 0, 230)), label);
    draw->AddText(ImVec2(pos.x + pad.x, pos.y + pad.y), scaleAlpha(ImGui::ColorConvertFloat4ToU32(textColor)), label);

    ImGui::PopID();
    return clicked;
}

void HellforgeTheme::DrawItemSlotFrame(const ImVec2& minPos, const ImVec2& maxPos) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (!draw) {
        return;
    }
    if (m_btnStone.texId != 0) {
        Draw9Slice(draw, m_btnStone, minPos, maxPos, 10.0f, 10.0f, 10.0f, 10.0f, 0.11f, 0.22f, 0.11f, 0.22f, IM_COL32(145, 138, 128, 245));
        draw->AddRectFilled(
            ImVec2(minPos.x + 6.0f, minPos.y + 6.0f),
            ImVec2(maxPos.x - 6.0f, maxPos.y - 6.0f),
            IM_COL32(6, 5, 5, 225));
    } else {
        draw->AddRectFilled(minPos, maxPos, IM_COL32(8, 7, 7, 240), 1.0f);
        draw->AddRect(minPos, maxPos, IM_COL32(138, 108, 60, 240), 1.0f, 0, 1.6f);
    }
}

void HellforgeTheme::PushPrimaryButtonStyle() {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.11f, 0.09f, 0.96f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.16f, 0.12f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.70f, 0.20f, 0.14f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.84f, 0.66f, 0.36f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 0.92f, 0.78f, 1.00f));
}

void HellforgeTheme::PopPrimaryButtonStyle() {
    ImGui::PopStyleColor(5);
}

} // namespace pd2dev
