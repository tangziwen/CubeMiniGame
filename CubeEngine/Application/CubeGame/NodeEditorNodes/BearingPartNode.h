#pragma once
#include "CubeGame/ResNode.h"
namespace tzw {
class BearPart;
struct BearingPartNode : public ResNode
{
public:
	BearingPartNode(BearPart * bear);

	virtual GamePart * getProxy();
	virtual void load(rapidjson::Value& partData);
	void syncName() override;
	std::string getResType() override;
private:
	BearPart * m_part;
};

}
