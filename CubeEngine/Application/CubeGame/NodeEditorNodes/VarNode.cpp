#include "2D/GUITitledFrame.h"
#include "VarNode.h"
#include "CubeGame/CannonPart.h"


namespace tzw
{
	VarNode::VarNode()
	{
		name =TR(u8"变量");
		m_attr = addOut(TR(u8"Self"));
		m_attr->m_localAttrValue.setInt(0);
		m_varName = "emptyFuckVar";
	}

	void VarNode::inspectionFields(GUIWindow& f)
{
    f.addTextInput("var/"+std::to_string(m_nodeID),u8"变量名",m_varName,[this](const std::string& v){m_varName=v;});
    f.addInteger("value/"+std::to_string(m_nodeID),u8"数值",getInt(),[this](int v){setInt(v);});
}

	void VarNode::load(rapidjson::Value& partData)
	{
		GraphNode::load(partData);
		m_attr->m_localAttrValue.setInt(partData["INT_VALUE"].GetInt());
		m_varName = partData["VarName"].GetString();
	}

	void VarNode::dump(rapidjson::Value& partDocObj, rapidjson::Document::AllocatorType& allocator)
	{
		GraphNode::dump(partDocObj, allocator);
		partDocObj.AddMember("INT_VALUE", m_attr->m_localAttrValue.getInt(), allocator);
		partDocObj.AddMember("VarName", m_varName, allocator);
	}

	int VarNode::getNodeClass()
	{
		return Node_CLASS_VAR;
	}

	void VarNode::setInt(int value)
	{
		m_attr->m_localAttrValue.setInt(value);
	}

	void VarNode::setFloat(float value)
	{
		m_attr->m_localAttrValue.setInt(value);
	}

	int VarNode::getInt()
	{
		return m_attr->m_localAttrValue.getInt();
	}

	float VarNode::getFloat()
	{
		return m_attr->m_localAttrValue.getFloat();
	}

	std::string VarNode::getVarName()
	{
		return m_varName;
	}
}
