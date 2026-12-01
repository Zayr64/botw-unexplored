#include "Font.h"

#include <cmath>
#include <fstream>

#include <switch.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <glad/glad.h>

#include "../Log.h"
#include "BasicVertices.h"
#include "../Utf8.h"

namespace
{
    // Glyphs are rendered at this height and scaled by each call. The console's font is wider than Arial at the
    // same height, so it gets a smaller one: 44 takes about the width Arial took at 48 (chosen on 25/11).
#ifndef SYSTEM_FONT_PIXELS
#define SYSTEM_FONT_PIXELS 44
#endif
    constexpr int FilePixels = 48;
    constexpr int SystemPixels = SYSTEM_FONT_PIXELS;
}

size_t split(const std::u32string& txt, std::vector<std::u32string>& strs, char32_t ch)
{
    size_t pos = txt.find(ch);
    size_t initialPos = 0;
    strs.clear();
    while (pos != std::u32string::npos) { strs.push_back(txt.substr(initialPos, pos - initialPos)); initialPos = pos + 1; pos = txt.find(ch, initialPos); }
    strs.push_back(txt.substr(initialPos));
    return strs.size();
}

int Font::Load(const std::string& filepath)
{
    Log("FONT: begin");
    if (FT_Init_FreeType(&m_FreeType))
    {
        Log("Freetype: Could not init FreeType Library");
        return -1;
    }
    Log("FONT: FreeType initialized");

    if (FT_New_Face(m_FreeType, filepath.c_str(), 0, &m_Face))
    {
        Log("Freetype: Failed to load font");
        FT_Done_FreeType(m_FreeType);
        m_FreeType = nullptr;
        return -1;
    }
    return Setup(filepath, FilePixels);
}

int Font::LoadSystem()
{
    Log("FONT: begin (system font)");
    Result rc = plInitialize(PlServiceType_User);
    if (R_FAILED(rc))
    {
        Log("FONT: pl service failed", static_cast<int>(rc));
        return -1;
    }
    PlFontData font = {};
    rc = plGetSharedFontByType(&font, PlSharedFontType_Standard);
    if (R_FAILED(rc) || font.address == nullptr || font.size == 0)
    {
        Log("FONT: system font failed", static_cast<int>(rc));
        plExit();
        return -1;
    }
    if (FT_Init_FreeType(&m_FreeType))
    {
        Log("Freetype: Could not init FreeType Library");
        plExit();
        return -1;
    }
    if (FT_New_Memory_Face(m_FreeType, static_cast<const FT_Byte*>(font.address), static_cast<FT_Long>(font.size), 0,
                           &m_Face))
    {
        Log("Freetype: Failed to load the system font");
        FT_Done_FreeType(m_FreeType);
        m_FreeType = nullptr;
        plExit();
        return -1;
    }
    m_SystemFont = true;
    Log("FONT: system font, bytes:", static_cast<int>(font.size));

    // The buttons' symbols, as the HOME menu draws them (zayr30); the bar draws its own caps without them.
    PlFontData ext = {};
    if (R_SUCCEEDED(plGetSharedFontByType(&ext, PlSharedFontType_NintendoExt)) && ext.address != nullptr && ext.size > 0 &&
        !FT_New_Memory_Face(m_FreeType, static_cast<const FT_Byte*>(ext.address), static_cast<FT_Long>(ext.size), 0,
                            &m_ExtFace))
        Log("FONT: button symbols (Nintendo Extension), bytes:", static_cast<int>(ext.size));
    else
    {
        m_ExtFace = nullptr;
        Log("FONT: no Nintendo Extension font: the buttons are drawn");
    }
    const int result = Setup("system font", SystemPixels);
#ifdef BOTW_COMPANION
    if (result > 0)
    {
        // The font of the game's texts, a little smaller because it is wider, and that of its titles
        LoadPictures("sdmc:/switch/botw-companion/fonts/text.bin", 0, 0.94f);
        LoadPictures("sdmc:/switch/botw-companion/fonts/title.bin", TitleBase, 1.0f);
    }
#endif
    return result;
}

#ifdef BOTW_COMPANION
// The letters of a font of the game as the characters from `base` on, their capitals `size` times as tall as those of
// the console's font. Without the file, or with a bad one, the console's font stays.
bool Font::LoadPictures(const std::string& path, uint32_t base, float size)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff length = file.is_open() ? static_cast<std::streamoff>(file.tellg()) : 0;
    std::vector<uint8_t> bytes(length > 0 ? static_cast<size_t>(length) : 0);
    file.seekg(0);
    PictureFont::Data data;
    if (bytes.empty() || !file.read(reinterpret_cast<char*>(bytes.data()), length) || !PictureFont::Parse(bytes, data) ||
        FT_Load_Char(m_Face, 'H', FT_LOAD_RENDER))
    {
        Log("FONT: the console's font stays, no letters in", path);
        return false;
    }
    const float scale = size * static_cast<float>(m_Face->glyph->bitmap_top) / static_cast<float>(data.capital);
    for (const auto& entry : data.glyphs)
    {
        const uint32_t character = base + entry.first;
        m_Pictures[character] = {entry.second, scale};
        // Already made from the console's font (the space)
        const auto old = m_Characters.find(character);
        if (old != m_Characters.end())
        {
            glDeleteTextures(1, &old->second.TextureID);
            m_Characters.erase(old);
        }
    }
    Log("FONT: letters of the game from " + path + ":", static_cast<int>(data.glyphs.size()));
    return true;
}

bool Font::HasTitleLetter(char letter) const
{
    return m_Pictures.count(TitleBase + static_cast<unsigned char>(letter)) != 0;
}

bool Font::LoadPictureGlyph(uint32_t character)
{
    const auto picture = m_Pictures.find(character);
    if (picture == m_Pictures.end())
        return false;

    const PictureFont::Glyph& glyph = picture->second.glyph;
    const bool visible = !glyph.pixels.empty();
    unsigned int texture = 0;
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, glyph.width, glyph.height, 0, GL_RED, GL_UNSIGNED_BYTE,
                 visible ? glyph.pixels.data() : nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (visible) // the titles are drawn at a third of their size
        glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, visible ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    const auto scaled = [&](int value) { return static_cast<int>(std::lround(static_cast<float>(value) * picture->second.scale)); };
    m_Characters.emplace(character, Character{
        texture,
        glm::ivec2(scaled(glyph.width), scaled(glyph.height)),
        glm::ivec2(scaled(glyph.left), scaled(glyph.top)),
        static_cast<unsigned int>(scaled(glyph.advance)) << 6
    });
    return true;
}
#endif

int Font::Setup(const std::string& name, int pixels)
{
    Log("FONT: face loaded");

    FT_Set_Pixel_Sizes(m_Face, 0, pixels);
    if (m_ExtFace)
        FT_Set_Pixel_Sizes(m_ExtFace, 0, pixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    std::string vertexShaderSource = R"text(
        #version 330 core
        layout (location = 0) in vec3 vertex;
        layout (location = 2) in vec2 textureCoords;
        out vec2 TexCoords;
        uniform mat4 u_ProjectionMatrix = mat4(1.0);
        uniform mat4 u_ViewMatrix = mat4(1.0);
        uniform mat4 u_ModelMatrix = mat4(1.0);
        uniform vec2 u_Size = vec2(1.0, 1.0);
        void main()
        {
            gl_Position = u_ProjectionMatrix * u_ViewMatrix * u_ModelMatrix * vec4(vertex.xy * u_Size, 0.0, 1.0);
            TexCoords = textureCoords;
        }
    )text";

    std::string fragmentShaderSource = R"text(
        #version 330 core
        in vec2 TexCoords;
        out vec4 color;
        uniform sampler2D text;
        uniform vec3 textColor = vec3(1.0, 1.0, 1.0);
        void main()
        {
            vec4 sampled = vec4(1.0, 1.0, 1.0, texture(text, TexCoords).r);
            color = vec4(textColor, 1.0) * sampled;
        }
    )text";

    m_Shader = ShaderLoader::CreateShaderFromSource(vertexShaderSource, fragmentShaderSource);
    if (m_Shader.m_id == 0)
    {
        Log("FONT: shader creation failed");
        return -1;
    }

    glm::vec3 vertexPositions[4] = {
        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 0.0f),
        glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(1.0f, 1.0f, 0.0f)
    };
    uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
    glm::vec2 textureCoords[4] = {
        glm::vec2(0.0f, 0.0f), glm::vec2(0.0f, 1.0f),
        glm::vec2(1.0f, 1.0f), glm::vec2(1.0f, 0.0f)
    };
    for (int i = 0; i < 4; i++)
    {
        TextureVertex vertex;
        vertex.position = vertexPositions[i];
        vertex.textureCoord = textureCoords[i];
        m_Mesh.AddVertex(vertex);
    }
    for (int i = 0; i < 6; i++)
        m_Mesh.AddIndex(indices[i]);
    m_Mesh.Update();

    const int maxCountOfEachChar = 300;
    m_CharMesh.m_UseDynamicBuffer = true;
    m_CharMesh.m_DynamicBufferSize = sizeof(TextureVertex) * 4 * maxCountOfEachChar;
    m_CharMesh.CreateEmptyBuffer();

    m_Initialized = true;
    if (!LoadGlyph(' '))
    {
        Log("FONT: failed to load fallback glyph");
        m_Initialized = false;
        return -1;
    }

    Log("Loaded font", name.c_str());
    return 1;
}

bool Font::LoadGlyph(uint32_t character)
{
    if (m_Characters.find(character) != m_Characters.end())
        return true;
#ifdef BOTW_COMPANION
    if (LoadPictureGlyph(character))
        return true;
#endif

    // A character the font does not have may be one of the buttons' symbols of the extension font
    FT_Face face = m_Face;
    if (m_ExtFace && face && FT_Get_Char_Index(face, character) == 0 && FT_Get_Char_Index(m_ExtFace, character) != 0)
        face = m_ExtFace;
    if (face == nullptr || FT_Load_Char(face, character, FT_LOAD_RENDER))
    {
        Log("Freetype: Failed to load glyph", static_cast<int>(character));
        return false;
    }

    unsigned int texture = 0;
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, face->glyph->bitmap.width, face->glyph->bitmap.rows,
                 0, GL_RED, GL_UNSIGNED_BYTE, face->glyph->bitmap.buffer);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    m_Characters.emplace(character, Character{
        texture,
        glm::ivec2(face->glyph->bitmap.width, face->glyph->bitmap.rows),
        glm::ivec2(face->glyph->bitmap_left, face->glyph->bitmap_top),
        static_cast<unsigned int>(face->glyph->advance.x)
    });
    return true;
}

bool Font::HasGlyph(uint32_t character)
{
    if (m_Face && FT_Get_Char_Index(m_Face, character) != 0)
        return true;
    return m_ExtFace && FT_Get_Char_Index(m_ExtFace, character) != 0;
}

glm::vec2 Font::GlyphTopBottom(uint32_t character, float scale)
{
    const Character& ch = GetCharacter(character);
    return glm::vec2(ch.Bearing.y * scale, (ch.Bearing.y - ch.Size.y) * scale);
}

const Character& Font::GetCharacter(uint32_t character)
{
    if (LoadGlyph(character))
        return m_Characters.at(character);
    if (character != '?')
        return GetCharacter('?');

    static const Character empty = {0, glm::ivec2(0), glm::ivec2(0), 0};
    return empty;
}

glm::vec2 Font::RenderText(const std::string& text, glm::vec2 position, float scale, glm::vec3 color, int align)
{
    m_Shader.Bind();
    m_Shader.SetUniform("text", 0);
    m_Shader.SetUniform("textColor", color);
    m_Shader.SetUniform("u_ProjectionMatrix", *m_ProjectionMatrix);
    m_Shader.SetUniform("u_ViewMatrix", *m_ViewMatrix);
    glActiveTexture(GL_TEXTURE0);

    const glm::vec2 startPos(position.x, position.y);
    glm::vec2 textSize(0.0f);
    const std::u32string unicodeText = Utf8::Decode(text);
    std::vector<glm::vec2> characterPositions(unicodeText.length());
    for (size_t i = 0; i < unicodeText.length(); i++)
    {
        const Character& ch = GetCharacter(unicodeText[i]);
        characterPositions[i] = glm::vec2(position.x + ch.Bearing.x * scale, position.y - (ch.Size.y - ch.Bearing.y) * scale);
        position.x += (ch.Advance >> 6) * scale;
    }
    textSize.x = position.x - startPos.x;

    for (size_t i = 0; i < unicodeText.length(); i++)
    {
        const Character& ch = GetCharacter(unicodeText[i]);
        glm::vec2 pos = characterPositions[i];
        if (align == ALIGN_CENTER) pos.x -= textSize.x / 2;
        else if (align == ALIGN_RIGHT) pos.x -= textSize.x;

        const float w = ch.Size.x * scale;
        const float h = ch.Size.y * scale;
        if (h > textSize.y) textSize.y = h;
        glm::mat4 modelMatrix(1.0f);
        modelMatrix = glm::translate(modelMatrix, glm::vec3(pos, 0.0f));
        m_Shader.SetUniform("u_ModelMatrix", modelMatrix);
        m_Shader.SetUniform("u_Size", glm::vec2(w, h));
        glBindTexture(GL_TEXTURE_2D, ch.TextureID);
        m_Mesh.Render();
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    m_Shader.Unbind();
    return textSize;
}

float Font::MeasureText(const std::string& text, float scale)
{
    float width = 0.0f;
    for (uint32_t character : Utf8::Decode(text))
        width += (GetCharacter(character).Advance >> 6) * scale;
    return width;
}

void Font::BeginBatch()
{
    m_CharsToRender.clear();
}

glm::vec2 Font::AddTextToBatch(const std::string& text, glm::vec2 position, float scale, glm::vec3 color, int align, float maxWidth)
{
    glm::vec2 itPosition(position);
    const glm::vec2 startPosition(position);
    glm::vec2 textSize(0.0f);
    const std::u32string unicodeText = Utf8::Decode(text);
    for (uint32_t character : unicodeText)
        GetCharacter(character);

    std::vector<std::u32string> words;
    split(unicodeText, words, U' ');
    std::vector<glm::vec2> charPositions;
    for (std::u32string& word : words)
    {
        glm::vec2 itPositionWord = itPosition;
        for (size_t c = 0; c < word.length() + 1; c++)
            itPositionWord.x += (GetCharacter(c == word.length() ? ' ' : word[c]).Advance >> 6) * scale;

        float wordRightX = itPositionWord.x;
        if (!word.empty())
            wordRightX += GetCharacter(word.back()).Bearing.x * scale;

        for (size_t c = 0; c < word.length() + 1; c++)
        {
            const Character& ch = GetCharacter(c == word.length() ? ' ' : word[c]);
            if (maxWidth > 0.0f && wordRightX > startPosition.x + maxWidth && itPositionWord.y == itPosition.y)
            {
                itPosition.x = startPosition.x;
                itPosition.y -= 50.0f * scale;
            }
            charPositions.emplace_back(itPosition.x + ch.Bearing.x * scale, itPosition.y - (ch.Size.y - ch.Bearing.y) * scale);
            if (ch.Size.y * scale > textSize.y) textSize.y = ch.Size.y * scale;
            itPosition.x += (ch.Advance >> 6) * scale;
        }
    }
    textSize = glm::abs(itPosition - startPosition);

    for (size_t i = 0; i < unicodeText.length(); i++)
    {
        glm::vec2 charPosition = charPositions[i];
        if (align == ALIGN_CENTER) charPosition.x -= textSize.x / 2;
        else if (align == ALIGN_RIGHT) charPosition.x -= textSize.x;
        m_CharsToRender[unicodeText[i]].emplace_back(unicodeText[i], charPosition, scale, color, align);
    }
    return textSize;
}

void Font::RenderBatch()
{
    glm::vec2 textureCoords[4] = {
        glm::vec2(0.0f, 0.0f), glm::vec2(0.0f, 1.0f),
        glm::vec2(1.0f, 1.0f), glm::vec2(1.0f, 0.0f)
    };
    m_Shader.Bind();
    m_Shader.SetUniform("text", 0);
    m_Shader.SetUniform("u_ProjectionMatrix", *m_ProjectionMatrix);
    m_Shader.SetUniform("u_ViewMatrix", *m_ViewMatrix);

    constexpr size_t MaxGlyphsPerBatch = 300;
    for (auto& entry : m_CharsToRender)
    {
        std::vector<Text>& texts = entry.second;
        const Character& ch = GetCharacter(entry.first);
        std::vector<bool> rendered(texts.size(), false);
        for (size_t groupStart = 0; groupStart < texts.size(); ++groupStart)
        {
            if (rendered[groupStart])
                continue;
            const glm::vec3 color = texts[groupStart].color;
            size_t added = 0;
            for (size_t textIndex = groupStart; textIndex < texts.size(); ++textIndex)
            {
                if (rendered[textIndex] || texts[textIndex].color != color)
                    continue;
                if (added == MaxGlyphsPerBatch)
                {
                    glBindTexture(GL_TEXTURE_2D, ch.TextureID);
                    m_Shader.SetUniform("u_ModelMatrix", glm::mat4(1.0f));
                    m_Shader.SetUniform("u_Size", glm::vec2(1.0f));
                    m_Shader.SetUniform("textColor", color);
                    m_CharMesh.Update();
                    m_CharMesh.Render();
                    m_CharMesh.Clear();
                    added = 0;
                }
                const Text& text = texts[textIndex];
                const float w = ch.Size.x * text.scale;
                const float h = ch.Size.y * text.scale;
                glm::vec3 vertexPositions[4];
                BasicVertices::Quad::ConstructFromBottomleft(vertexPositions, text.position, w, h);
                for (int i = 0; i < 4; ++i)
                {
                    TextureVertex vertex;
                    vertex.position = vertexPositions[i];
                    vertex.textureCoord = textureCoords[i];
                    m_CharMesh.AddVertex(vertex);
                }
                for (int i = 0; i < 6; ++i)
                    m_CharMesh.AddIndex(BasicVertices::Quad::Indices[i] + m_CharMesh.GetVertices().size() - 4);
                rendered[textIndex] = true;
                ++added;
            }
            if (added != 0)
            {
                glBindTexture(GL_TEXTURE_2D, ch.TextureID);
                m_Shader.SetUniform("u_ModelMatrix", glm::mat4(1.0f));
                m_Shader.SetUniform("u_Size", glm::vec2(1.0f));
                m_Shader.SetUniform("textColor", color);
                m_CharMesh.Update();
                m_CharMesh.Render();
                m_CharMesh.Clear();
            }
        }
    }
    m_CharsToRender.clear();
    m_Shader.Unbind();
}

void Font::Destroy()
{
    m_Shader.Delete();
    for (const auto& entry : m_Characters)
        glDeleteTextures(1, &entry.second.TextureID);
    m_Characters.clear();
#ifdef BOTW_COMPANION
    m_Pictures.clear();
#endif
    m_Mesh.Destroy();
    m_CharMesh.Destroy();
    if (m_ExtFace != nullptr)
    {
        FT_Done_Face(m_ExtFace);
        m_ExtFace = nullptr;
    }
    if (m_Face != nullptr)
    {
        FT_Done_Face(m_Face);
        m_Face = nullptr;
    }
    if (m_FreeType != nullptr)
    {
        FT_Done_FreeType(m_FreeType);
        m_FreeType = nullptr;
    }
    if (m_SystemFont)
    {
        plExit(); // after the face: its bytes are in the service's shared memory
        m_SystemFont = false;
    }
    m_Initialized = false;
}

Font::~Font()
{
    Destroy();
}
