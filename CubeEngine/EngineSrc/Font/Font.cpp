#include "Font.h"
#include <algorithm>
#include <set>
#include "../BackEnd/FontEngine.h"

namespace tzw {

Font::Font(std::string fontFilePath,unsigned int fontSize)
{
    m_face = new FT_Face();
    FontEngine::shared()->initFont(this,fontFilePath,fontSize);
    m_fontSize = fontSize;
    initAsciiData();
}

FT_Face *Font::face() const
{
    return m_face;
}

void Font::setFace(FT_Face *face)
{
    m_face = face;
}

unsigned int Font::getCharIndex(unsigned long c)
{
    return FT_Get_Char_Index( *m_face,c);
}

GlyphData Font::getGlyphDataFromChar(unsigned long c)
{
    FT_Load_Char(*m_face,c,FT_LOAD_DEFAULT | FT_LOAD_RENDER);
	//FT_Render_Glyph((*m_face)->glyph, FT_RENDER_MODE_NORMAL);
    GlyphData g;
    g.initFromFace(m_face,c);
    return g;
}

void Font::generateAsciiMap()
{
    GlyphAtlas atlas;
    for(int i =0;i<128;i++)
    {
        atlas.addGlyphData(getGlyphDataFromChar(i));
    }
    atlas.generate();
    atlas.test();
}

unsigned int Font::getFontSize() const
{
    return m_fontSize;
}

bool Font::isUnvisibleChar(unsigned long c)
{
    if(c<32)
    {
        return true;
    }
    else
    {
        return false;
    }
}


void Font::initAsciiData()
{
    m_glyphAtlas = new GlyphAtlas();
    for(int i =0;i<128;i++)
    {
        m_glyphAtlas->addGlyphData(getGlyphDataFromChar(i));
    }
    m_glyphAtlas->generate();
    m_glyphAtlas->generateGLTexture();
}

GlyphAtlas *Font::getGlyphAtlas() const
{
    return m_glyphAtlas;
}

int Font::advance(wchar_t c)
{
    auto found = m_advances.find(c);
    if (found != m_advances.end())
        return found->second;
    int pixels = 0;
    if (FT_Load_Char(*m_face, c, FT_LOAD_DEFAULT) == 0)
        pixels = static_cast<int>((*m_face)->glyph->advance.x >> 6);
    m_advances.emplace(c, pixels);
    return pixels;
}

GlyphAtlas* Font::atlasFor(const std::wstring& text)
{
    auto covers = [&text](GlyphAtlas* atlas)
    {
        return std::all_of(text.begin(), text.end(), [atlas](wchar_t c) { return atlas->getNode(c) != nullptr; });
    };
    if (covers(m_glyphAtlas))
        return m_glyphAtlas;
    for (auto* atlas : m_textAtlases)
        if (covers(atlas))
            return atlas;

    // Include ASCII so editing numbers and refreshing timers reuse the same texture.
    std::set<wchar_t> characters(text.begin(), text.end());
    for (wchar_t c = 32; c < 127; ++c)
        characters.insert(c);
    auto* atlas = new GlyphAtlas();
    for (wchar_t c : characters)
        atlas->addGlyphData(getGlyphDataFromChar(c));
    atlas->generate();
    atlas->generateGLTexture();
    atlas->texture()->setFilter(Texture::FilterType::Linear, 0);
    m_textAtlases.push_back(atlas);
    return atlas;
}

void Font::setGlyphAtlas(GlyphAtlas *glyphAtlas)
{
    m_glyphAtlas = glyphAtlas;
}

} // namespace tzw

