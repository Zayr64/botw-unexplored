#pragma once

#include <cstdint>
#include <string>
#include <map>
#include <vector>
#include <glm/vec2.hpp>

#include <ft2build.h>
#include FT_FREETYPE_H

#include "../PictureFont.h"
#include "Shader.h"
#include "Mesh.hpp"

#define ALIGN_LEFT 0
#define ALIGN_CENTER 1
#define ALIGN_RIGHT 2

struct Text
{
    Text(uint32_t ch, glm::vec2 p, float s, glm::vec3 c, int a) :
    character(ch), position(p), scale(s), color(c), align(a) {};

    uint32_t character;
    glm::vec2 position = glm::vec2(0.0f, 0.0f);
    float scale = 1.0f;
    glm::vec3 color = glm::vec3(1.0f, 1.0f, 1.0f);
    int align = ALIGN_LEFT;
};
struct Character {
    unsigned int TextureID;  // ID handle of the glyph texture
    glm::ivec2   Size;       // Size of glyph
    glm::ivec2   Bearing;    // Offset from baseline to left/top of glyph
    unsigned int Advance;    // Offset to advance to next glyph
};

class Font
{
public:
    Shader m_Shader;
    Mesh<TextureVertex> m_Mesh;
    Mesh<TextureVertex> m_CharMesh;

    std::map<uint32_t, Character> m_Characters;
    glm::mat4* m_ProjectionMatrix = nullptr;
    glm::mat4* m_ViewMatrix = nullptr;

    bool m_Initialized = false;

    std::map<uint32_t, std::vector<Text>> m_CharsToRender;

private:
    unsigned int m_Vao = 0;
    unsigned int m_Vbo = 0;
    FT_Library m_FreeType = nullptr;
    FT_Face m_Face = nullptr;
    FT_Face m_ExtFace = nullptr; // the console's Nintendo Extension font: the buttons' symbols (U+E000 on)

    bool m_SystemFont = false; // the face is the console's font: the pl service stays open until Destroy

#ifdef BOTW_COMPANION
    // The letters of the game's own fonts, with how much each is scaled to the size of the console's font
    struct Picture
    {
        PictureFont::Glyph glyph;
        float scale;
    };
    std::map<uint32_t, Picture> m_Pictures;
    bool LoadPictures(const std::string& path, uint32_t base, float size);
    bool LoadPictureGlyph(uint32_t character);
#endif

    bool LoadGlyph(uint32_t character);
    const Character& GetCharacter(uint32_t character);
    int Setup(const std::string& name, int pixels);

public:
#ifdef BOTW_COMPANION
    // Where the letters of the game's title font are: the one of 'A' is the character TitleBase + 'A'. Whether it has
    // a letter is told by what was read from its file: to FreeType the console's font has these characters too, as
    // empty boxes.
    static constexpr uint32_t TitleBase = 0xF100;
    bool HasTitleLetter(char letter) const;
#endif

    int Load(const std::string& filepath);

    // The console's own font (the HOME menu's, from the pl service), so no font file ships with the app; with it the
    // Nintendo Extension font, for the symbols of the buttons. The BotW Companion then takes the letters of the
    // game's own fonts, when they are on the SD card.
    int LoadSystem();

    // Whether this character can be drawn (by the font or, for the buttons' symbols, by the extension font).
    bool HasGlyph(uint32_t character);
    // Of one character drawn at this scale: its top and bottom above the baseline (bottom may be negative).
    glm::vec2 GlyphTopBottom(uint32_t character, float scale);

    void Destroy();

    void BeginBatch();

    glm::vec2 AddTextToBatch(const std::string& text, glm::vec2 position, float scale = 1.0f, glm::vec3 color = glm::vec3(1.0f), int align = ALIGN_LEFT, float maxWidth = -1.0f);

    void RenderBatch();

    glm::vec2 RenderText(const std::string& text, glm::vec2 position, float scale, glm::vec3 color, int align = ALIGN_LEFT);

    // Width of one line of text.
    float MeasureText(const std::string& text, float scale);

    ~Font();
};
