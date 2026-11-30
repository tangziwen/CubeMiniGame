#ifndef TZW_LABELNEW_H
#define TZW_LABELNEW_H
#include "../Font/Font.h"
#include "../Mesh/Mesh.h"
#include "../Interface/Drawable2D.h"

namespace tzw {

class LabelNew : public Drawable2D
{
public:
    LabelNew();
    ~LabelNew() override;
    static LabelNew * create(std::string theString);
    static LabelNew * create(std::string theString, Font * getFont);
    static LabelNew * create(Font * getFont);
    std::string getString() const;
    void setString(const std::string &getString);
    Font *getFont() const;
    void setFont(Font *font);
    void setWrapWidth(float width, float lineHeight);
    int lineCount() const { return static_cast<int>(m_lines.size()); }
    void showLines(int first,int count);
    void genMesh();
    void submitDrawCmd(DrawPassTypeMask requestedDrawPassMask, RenderQueue * queues, int requirementArg) override;
    void initAtlas();
private:
    void wrapLines();
    float m_wrapWidth=0, m_lineHeight=0;
    int m_firstLine=0, m_shownLines=1;
    std::vector<std::wstring> m_lines;
    GlyphAtlas * m_atlas;
    std::string m_string;
    Font * m_font;
    Mesh * m_mesh;
    MaterialInstance* m_textMaterial;
};

} // namespace tzw

#endif // TZW_LABELNEW_H
