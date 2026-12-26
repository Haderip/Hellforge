#pragma once

#include <Windows.h>
#include <GL/gl.h>
#include <imgui.h>

#include <filesystem>

namespace pd2dev {

struct UiTexture {
    GLuint texId = 0;
    int width = 0;
    int height = 0;
};

class HellforgeTheme {
public:
    void SetAssetDirectory(const std::filesystem::path& assetsDir);

    // Applies Diablo 2 gothic styling, loads serif fonts, and loads UI textures (with procedural fallback).
    // Must be called after ImGui::CreateContext() and before ImGui_ImplOpenGL3_Init().
    void Init(ImGuiIO& io);

    // Releases OpenGL texture resources. Must be called on the OpenGL render thread.
    void Shutdown();

    // Draws 9-sliced ornate stone/skull panel frame, parchment banner crest with crimson gems,
    // and top-right crimson close button inside the current ImGui window.
    // Advances the ImGui cursor cleanly below the banner.
    void DrawStoneWindowFrame(const char* title, const char* subtitle, bool* pOpen);

    // Renders a textured gothic tab button (crimson enamel when active, carved stone when inactive).
    bool DrawGothicTab(const char* label, bool active, float width);

    // Renders a textured primary action button (crimson enamel with burnished gold trim).
    bool DrawPrimaryButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f));

    // Renders a compact rarity selector button with color-coded text and gold highlight when active.
    bool DrawRarityButton(const char* label, const ImVec4& textColor, bool active);

    // Draws a recessed ornate item-slot frame behind the current sprite rectangle.
    void DrawItemSlotFrame(const ImVec2& minPos, const ImVec2& maxPos);

    // Fallback style helpers for standard ImGui buttons if needed.
    void PushPrimaryButtonStyle();
    void PopPrimaryButtonStyle();

    ImFont* TitleFont() const { return m_fontTitle; }
    ImFont* HeaderFont() const { return m_fontHeader; }
    ImFont* BodyFont() const { return m_fontBody; }

private:
    void LoadUiTextures();
    bool LoadTextureFromFile(const std::filesystem::path& path, UiTexture& outTex);
    void CreateStoneTextureFallback();
    void LoadGothicFonts(ImGuiIO& io);
    void ApplyImGuiColors();

    std::filesystem::path m_assetsDir;
    UiTexture m_panelFrame;
    UiTexture m_bannerHeader;
    UiTexture m_btnCrimson;
    UiTexture m_btnStone;
    GLuint m_stoneFallbackTex = 0;

    ImFont* m_fontTitle = nullptr;
    ImFont* m_fontHeader = nullptr;
    ImFont* m_fontBody = nullptr;
};

} // namespace pd2dev
