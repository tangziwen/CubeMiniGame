#ifndef TZW_GUIFRAME_H
#define TZW_GUIFRAME_H
#include "../Mesh/Mesh.h"
#include "../Interface/Drawable2D.h"

namespace tzw {

class GUIFrame: public Drawable2D
{
public:
    GUIFrame();
    ~GUIFrame() override;
    virtual void setRenderRect();
    void setCornerRadius(float radius);
    static GUIFrame * create(vec4 color,vec2 size);
    static GUIFrame * create(vec4 color);
    static GUIFrame * create(vec2 size);
    void syncRenderProxy(DrawableFrame& frame) override;
	void setContentSize(const vec2 &getContentSize) override;
    bool isInTheRect(vec2 touchPos);
	void setColor(vec4 color) override;
	void setColor(vec3 color) override;
protected:
    Mesh * m_mesh;
    float m_cornerRadius = 0;
};

} // namespace tzw

#endif // TZW_GUIFRAME_H
