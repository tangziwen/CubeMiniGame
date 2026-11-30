#pragma once
#include "CubeGame/GraphNode.h"
namespace tzw {
struct ConstantIntNode : public GraphNode
{
public:
	ConstantIntNode();
	void inspectionFields(GUIWindow& fields) override;
	void load(rapidjson::Value& partData) override;
	void dump(rapidjson::Value& partDocObj,
	                rapidjson::Document::AllocatorType& allocator) override;
	int getNodeClass() override;
private:
	NodeAttr * m_attr;
};

}
