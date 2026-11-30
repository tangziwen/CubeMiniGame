#include "2D/GUITitledFrame.h"
#include "ConstantIntNode.h"
#include "CubeGame/CannonPart.h"


namespace tzw
{
	ConstantIntNode::ConstantIntNode()
	{
		name =TR(u8"����");
		m_attr = addOut(TR(u8"Self"));
		m_attr->m_localAttrValue.setInt(0);
	}

	void ConstantIntNode::inspectionFields(GUIWindow& f)
{
    f.addInteger("constant/"+std::to_string(m_nodeID),u8"常量",m_attr->m_localAttrValue.getInt(),[this](int v){m_attr->m_localAttrValue.setInt(v);});
}

	void ConstantIntNode::load(rapidjson::Value& partData)
	{
		GraphNode::load(partData);
		m_attr->m_localAttrValue.setInt(partData["INT_VALUE"].GetInt());
	}

	void ConstantIntNode::dump(rapidjson::Value& partDocObj, rapidjson::Document::AllocatorType& allocator)
	{
		GraphNode::dump(partDocObj, allocator);
		partDocObj.AddMember("INT_VALUE", m_attr->m_localAttrValue.getInt(), allocator);
	}

	int ConstantIntNode::getNodeClass()
	{
		return Node_CLASS_CONSTANT_INT;
	}
}
