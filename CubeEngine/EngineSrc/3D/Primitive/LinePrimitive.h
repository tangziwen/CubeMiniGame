#ifndef TZW_LINEPRIMITIVE_H
#define TZW_LINEPRIMITIVE_H
#include "../../Interface/Drawable3D.h"
#include "../../Mesh/Mesh.h"
#include <vector>

namespace tzw {
struct LineInfo
{
	vec3 begin;
	vec3 end;
	vec3 color;
};

class LinePrimitive : public Drawable3D
{
public:
	LinePrimitive(vec3 begin, vec3 end);
	LinePrimitive();
	void syncRenderProxy(DrawableFrame& frame) override;
	void initBuffer();
	void append(vec3 begin, vec3 end, vec3 color = vec3(1, 1, 1));
	void setColor(vec3 color);
	void clear();
	int getLineCount() const;
private:
	void init();
	std::vector<LineInfo> m_segList;
	std::shared_ptr<Mesh> m_mesh;
	vec3 m_begin;
	vec3 m_end;
};

} // namespace tzw

#endif // TZW_LINEPRIMITIVE_H
