#include "2D/GUITitledFrame.h"
#include "BearPart.h"
#include "Interface/Drawable3D.h"
#include "3D/Primitive/CylinderPrimitive.h"
#include "Texture/TextureMgr.h"
#include "NodeEditorNodes/BearingPartNode.h"
#include "GameUISystem.h"
#include "GamePart.h"
#include "Island.h"
#include "Collision/PhysicsMgr.h"
#include "Utility/math/TbaseMath.h"
#include "BuildingSystem.h"
#include "3D/Model/Model.h"
#include "Base/TranslationMgr.h"
#include "3D/Primitive/CubePrimitive.h"
#include <Application\CubeGame\GamePartRenderNode.h>

// #include "EngineSrc/Collision/Physics6DOFConstraint.h"
namespace tzw
{
	float blockSize = 0.05;

BearPart::BearPart(std::string itemName)
{
	m_a = nullptr;
	m_b = nullptr;
	m_isFlipped = false;
	m_node = nullptr;
	m_constrain = nullptr;
	

	m_isSteering = false;
	m_isAngleLimit = false;
	m_angleLimitLow = -30.0f;
	m_angleLimitHigh = 30.0f;


	GamePart::initFromItemName(itemName);
	
	BearPart::generateName();

	m_xrayMat = MaterialInstance::createFromMaterial("PartXRay");

}

	void BearPart::updateFlipped()
	{
		if(!m_node) return;
		if(m_isFlipped)
		{
			static_cast<GamePartRenderNode *>(m_node)->setState("isFlipped");
		}
		else
		{
			static_cast<GamePartRenderNode *>(m_node)->setState("default");
		}
		static_cast<GamePartRenderNode *>(m_node)->forceUpdate();
		return;
	}

int BearPart::getAttachmentCount()
{
	return 2;
}

BearPart::~BearPart()
{
	auto nodeEditor = m_parent->getVehicle()->getEditor();
	nodeEditor->removeNode(m_graphNode);
	delete m_graphNode;
	if(m_constrain) 
	{
		PhysicsMgr::shared()->removeConstraint(m_constrain);
		delete m_constrain;
	}
	
}

void BearPart::load(rapidjson::Value& constraintData)
{
	m_isFlipped = constraintData["isFlipped"].GetBool();
	updateFlipped();
    static_cast<ResNode *> (m_graphNode)->syncName();
}

void BearPart::setIsSteering(bool isSteering)
{
	m_isSteering = isSteering;
	if(m_constrain && m_isEnablePhysics)
	{
		if(m_isSteering)
		{
			m_constrain->enableAngularMotor(true, 0.0f, 10000.0f);
		}
		else 
		{
			m_constrain->enableAngularMotor(false, 0.0f, 10000.0f);
		}
	}

}

bool BearPart::getIsSteering() const
{
	return m_isSteering;
}

void BearPart::setAngleLimit(bool isAngleLimit, float low, float high)
{
	m_isAngleLimit = isAngleLimit;
	m_angleLimitLow = low;
	m_angleLimitHigh = high;
	if(m_constrain && m_isEnablePhysics)
	{
		if(m_isAngleLimit)
		{
			m_constrain->setLimit(m_angleLimitLow* (TbaseMath::PI_OVER_180), m_angleLimitHigh * (TbaseMath::PI_OVER_180));
		}
		else 
		{
			m_constrain->setLimit(1, -1);
		}
	}
}

void BearPart::getAngleLimit(bool& isAngleLimit, float& low, float& high) const
{
	isAngleLimit = m_isAngleLimit;
	low = m_angleLimitLow;
	high = m_angleLimitHigh;
}

void BearPart::generateName()
{
	char formatName[512];
	sprintf_s(formatName, 512, TRC(u8"轴承 %s"),genShortName().c_str());
	setName(formatName);
}

	GamePartType BearPart::getType()
	{
		return GamePartType::GAME_PART_BEARING;
	}

	void BearPart::enableAngularMotor(bool enableMotor, float targetVelocity, float maxMotorImpulse)
	{
		if(m_constrain)
		{
			float factor = m_isFlipped?-1.0f:1.0f;
			m_constrain->enableAngularMotor(enableMotor, targetVelocity * factor, maxMotorImpulse);
		}
	}

	void BearPart::inspectFields(GUIWindow& f)
{
    inspectName(f);
    f.addButton("direction",m_isFlipped ? u8"旋转方向   右" : u8"旋转方向   左",[this]{m_isFlipped=!m_isFlipped; updateFlipped();});
    f.addCheckBox("steer",u8"舵机",getIsSteering(),[this](bool value){setIsSteering(value);});
    bool limit; float low,high;
    getAngleLimit(limit,low,high);
    f.addCheckBox("limit",u8"角度限制",limit,[this,low,high](bool value){setAngleLimit(value,low,high);});
    if (limit)
    {
        f.addNumber("min",u8"最小角度",low,[this](float v){bool b; float l,h; getAngleLimit(b,l,h); setAngleLimit(b,v,h);});
        f.addNumber("max",u8"最大角度",high,[this](float v){bool b; float l,h; getAngleLimit(b,l,h); setAngleLimit(b,l,v);});
    }
}
	static Matrix44 groupMatNode(vec3 pos, vec3 normal, vec3 up, Matrix44 reservedMat)
	{
	Matrix44 mat;
	auto data = mat.data();
	vec3 right = vec3::CrossProduct(normal * -1, up);
	data[0] = right.x;
	data[1] = right.y;
	data[2] = right.z;
	data[3] = 0.0;

	data[4] = up.x;
	data[5] = up.y;
	data[6] = up.z;
	data[7] = 0.0;

	data[8] = normal.x;
	data[9] = normal.y;
	data[10] = normal.z;
	data[11] = 0.0;

	data[12] = pos.x;
	data[13] = pos.y;
	data[14] = pos.z;
	data[15] = 1.0;

	return reservedMat * mat;
	}
	bool BearPart::isNeedDrawInspect()
	{
		return true;
	}

	void BearPart::updateConstraintState()
	{

		if(m_constrain)
		{
			if(m_isEnablePhysics)
			{
				PhysicsMgr::shared()->removeConstraint(m_constrain);
			}
			delete m_constrain;
		}
		m_constrain = nullptr;
		auto attachA = m_a;
		auto attachB = m_b;
		if (attachA && attachB) 
		{
			auto partA = attachA->m_parent;
			auto partB = attachB->m_parent;

			vec3 worldPosA, worldNormalA, worldUpA;
			attachA->getAttachmentInfoWorld(worldPosA, worldNormalA, worldUpA);
			vec3 worldPosB, worldNormalB, worldUpB;
			attachB->getAttachmentInfoWorld(worldPosB, worldNormalB, worldUpB);
			vec3 hingeDir = (worldPosB - worldPosA).normalized();
			vec3 center = (worldPosB + worldPosA) * 0.5f;
			//same point's transform in A Island local and B Island local, and it alway use Z axis!!!! and it is a same
			Matrix44 frameInA;
			frameInA = setUpFrameFromZ(worldPosA, hingeDir, partA->m_parent->m_node->getTransform().inverted());
			Matrix44 frameInB;
			frameInB = setUpFrameFromZ(worldPosA, hingeDir, partB->m_parent->m_node->getTransform().inverted());
			auto constrain = PhysicsMgr::shared()->createHingeConstraint(partA->m_parent->m_rigid, partB->m_parent->m_rigid, frameInA, frameInB);
			m_constrain = constrain;
		}
		if(m_isEnablePhysics)
		{
			if(m_constrain)
			{
				PhysicsMgr::shared()->addConstraint(m_constrain, true);
			}
		}
	}

	void BearPart::toggle(int signal)
	{
		float speedResult = 10.f;
		if(getIsSteering())
		{
			if(signal!= 0)
			{
				enableAngularMotor(true, speedResult * signal, 50);
			}else
			{
				enableAngularMotor(true, 0, 10000000.0f);
			}
		}else
		{
			if(signal!= 0)
			{
				enableAngularMotor(true, speedResult * signal, 50);
			}else
			{
				enableAngularMotor(false, speedResult, 50);
			}
		}
	}

	void BearPart::onUpdate(float dt)
	{
		auto cylinderIndicator = static_cast<GamePartRenderNode *> (m_node);
		if(BuildingSystem::shared()->isIsInXRayMode())
		{
			cylinderIndicator->setRenderMode(GamePartRenderNode::RenderMode::AFTER_DEPTH);
		}
		else
		{
			cylinderIndicator->setRenderMode(GamePartRenderNode::RenderMode::COMMON);
		
		}
	}

	void BearPart::AddOnVehicle(Vehicle* vehicle)
	{
		m_graphNode = new BearingPartNode(this);
		vehicle->getEditor()->addNode(m_graphNode);
	}

	void BearPart::enablePhysics(bool isEnable)
{
	GameConstraint::enablePhysics(isEnable);
	if(isEnable) 
	{
		if(m_constrain)
		{
			delete m_constrain;
			m_constrain = nullptr;
		}
		if(!m_constrain) 
		{
			auto attachA = m_a;
			auto attachB = m_b;
			if (attachA && attachB) 
			{
				// createConstraintImp();
				updateConstraintState();
				// PhysicsMgr::shared()->addConstraint(m_constrain, true);
			}
		}
		else 
		{
			tlog("before add Constraint 1 the Hinge Angle is %f",m_constrain->getHingeAngle());
			PhysicsMgr::shared()->addConstraint(m_constrain, true);
		}
		if(m_isSteering)
		{
			m_constrain->enableAngularMotor(true, 0.0f, 10000.0f);
		}

		if(m_isAngleLimit)
		{
			m_constrain->setLimit(m_angleLimitLow* (TbaseMath::PI_OVER_180), m_angleLimitHigh * (TbaseMath::PI_OVER_180));
		}
	}
	else 
	{
		if(m_constrain) 
		{
			tlog("remove 1 the Hinge Angle is %f",m_constrain->getHingeAngle());
			PhysicsMgr::shared()->removeConstraint(m_constrain);
			tlog("remove 2 the Hinge Angle is %f",m_constrain->getHingeAngle());
		}
	}
}

void BearPart::dump(rapidjson::Value& partData, rapidjson::Document::AllocatorType& allocator)
{
	GameConstraint::dump(partData, allocator);
	partData.AddMember("Type", "Bearing", allocator);
	
	partData.AddMember("from", std::string(m_b->getGUID()), allocator);

	partData.AddMember("isSteering", getIsSteering(), allocator);

	bool isLimit;
	float low,high;
	getAngleLimit(isLimit, low, high);
	partData.AddMember("isAngleLimit", isLimit, allocator);
	partData.AddMember("AngleLimitLow", low, allocator);
	partData.AddMember("AngleLimitHigh", high, allocator);
	if(m_a)
	{
		partData.AddMember("to", std::string(m_a->getGUID()), allocator);
	}
	dumpAttach(partData, allocator);
	partData.AddMember("UID", std::string(getGUID()), allocator);
	partData.AddMember("isFlipped", m_isFlipped, allocator);
}

Attachment* BearPart::getFirstAttachment()
{
	return m_attachment[0];
}

Attachment* BearPart::getAttachment(int index)
{
	return m_attachment[index];
}
}

