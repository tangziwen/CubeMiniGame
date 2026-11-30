#include "LabelNew.h"
#include "RetainedUISystem.h"
#include "../Scene/SceneMgr.h"
#include "../Font/FontMgr.h"
#include "Utility/misc/Tmisc.h"
#include <algorithm>
namespace tzw {

LabelNew::LabelNew() : m_atlas(nullptr)
{
    m_mesh = new Mesh();
    m_textMaterial = RetainedUISystem::shared()->acquireTextMaterial();
    m_material = m_textMaterial;
    m_material->setVar("color", getColor());
    m_material->setVar("TU_color", getColor());
    setCamera(g_GetCurrScene()->defaultGUICamera());
}

LabelNew::~LabelNew()
{
    RetainedUISystem::shared()->retireGeometry(m_mesh, m_textMaterial);
}

LabelNew *LabelNew::create(std::string theString)
{
    return LabelNew::create(theString,FontMgr::shared()->getDefaultFont());
}

LabelNew *LabelNew::create(std::string theString, Font *font)
{
    auto obj = new LabelNew();
    obj->m_string = theString;
    obj->m_font = font;
    obj->genMesh();
    return obj;
}

LabelNew *LabelNew::create(Font *font)
{
    auto obj = new LabelNew();
    obj->m_string = " ";
    obj->m_font = font;
    return obj;
}

std::string LabelNew::getString() const
{
    return m_string;
}

void LabelNew::setString(const std::string &string)
{
    if(m_string  == string) return;
    m_string = string;
    wrapLines();
    genMesh();
    if(onLayoutChanged)onLayoutChanged();
}

Font *LabelNew::getFont() const
{
    return m_font;
}

void LabelNew::setFont(Font *font)
{
    m_font = font;
    wrapLines();
    genMesh();
    if(onLayoutChanged)onLayoutChanged();
}

void LabelNew::setWrapWidth(float width, float lineHeight)
{
    if (width == m_wrapWidth && lineHeight == m_lineHeight)
        return;
    m_wrapWidth = width;
    m_lineHeight = lineHeight;
    wrapLines();
    genMesh();
}
void LabelNew::showLines(int first, int count)
{
    if (m_firstLine == first && m_shownLines == count)
        return;
    m_firstLine = first;
    m_shownLines = count;
    genMesh();
}
void LabelNew::wrapLines()
{
    if (m_wrapWidth <= 0)
        return;
    const auto text = Tmisc::StringToWString(m_string);
    m_lines.clear();
    size_t start = 0;
    while (start < text.size())
    {
        size_t pos = start, lastSpace = std::wstring::npos;
        float width = 0;
        for (; pos < text.size() && text[pos] != L'\n'; ++pos)
        {
            float advance = m_font->advance(text[pos]);
            if (pos > start && width + advance > m_wrapWidth)
                break;
            width += advance;
            if (text[pos] == L' ' || text[pos] == L'\t')
                lastSpace = pos;
        }
        if (pos < text.size() && text[pos] != L'\n' && lastSpace != std::wstring::npos && lastSpace > start)
            pos = lastSpace;
        m_lines.emplace_back(text.substr(start, pos - start));
        start = pos;
        if (start < text.size() && text[start] == L'\n')
            ++start;
        else
            while (start < text.size() && (text[start] == L' ' || text[start] == L'\t'))
                ++start;
    }
    if (m_lines.empty())
        m_lines.emplace_back();
}
void LabelNew::genMesh()
{
    initAtlas();
    m_mesh->clear();
    unsigned short indices[] = {
        0, 1, 2, 0, 2, 3,
    };
    int penX = 0, penY = 0;
    int preMaxWidth = 0;
    std::wstring wideCharStr;
    if (m_wrapWidth > 0)
    {
        int end = std::min(lineCount(), m_firstLine + m_shownLines);
        for (int i = m_firstLine; i < end; ++i)
        {
            if (i > m_firstLine)
                wideCharStr += L'\n';
            wideCharStr += m_lines[i];
        }
    }
    else
        wideCharStr = Tmisc::StringToWString(m_string);
    for (auto c : wideCharStr)
    {
        if (c == L'\n')
        {
            preMaxWidth = std::max(penX, preMaxWidth);
            penY -= m_wrapWidth > 0 ? int(m_lineHeight) : int(m_font->getFontSize()) + 10;
            penX = 0;
            continue;
        }
        auto gNode = m_atlas->getNode(c);
        if (!gNode)
            continue;
        if (gNode->m_data.width && gNode->m_data.rows && !m_font->isUnvisibleChar(c))
        {
            const float left = float(penX + gNode->m_data.left);
            const float top = float(penY + gNode->m_data.top);
            const float right = left + gNode->m_data.width;
            const float bottom = top - gNode->m_data.rows;
            VertexData vertices[] = {
                VertexData({left, bottom, -1}, gNode->UV(0, 1)),
                VertexData({right, bottom, -1}, gNode->UV(1, 1)),
                VertexData({right, top, -1}, gNode->UV(1, 0)),
                VertexData({left, top, -1}, gNode->UV(0, 0)),
            };
            auto base = static_cast<unsigned>(m_mesh->getVerticesSize());
            m_mesh->addVertices(vertices, 4);
            for (auto index : indices)
                m_mesh->addIndex(base + index);
        }

        penX += gNode->m_data.advance;
    }
    int result_width = std::max(penX, preMaxWidth);
    setContentSize(vec2(result_width, abs(penY) + m_font->getFontSize()));
    m_mesh->finish();
}

void LabelNew::submitDrawCmd(DrawPassTypeMask requestedDrawPassMask, RenderQueue * queues, int requirementArg)
{
	if(getIsVisible() && m_atlas && !m_mesh->isEmpty())
	{
	    //m_material->setVar("color", getUniformColor());
	    m_material->setTex("SpriteTexture",m_atlas->texture());
	    RenderCommand command(m_mesh,m_material,this, DrawPassType::GUI);
	    setUpTransFormation(command.m_transInfo);
	    command.setZorder(getCustomRenderPriority());
	    queues->addRenderCommand(command, requirementArg);
    }
}

void LabelNew::initAtlas()
{
    m_atlas = m_font->atlasFor(Tmisc::StringToWString(m_string));
    m_material->setTex("SpriteTexture",m_atlas->texture());
}

} // namespace tzw
