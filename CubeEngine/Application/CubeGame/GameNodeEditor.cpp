#include "GameNodeEditor.h"
#include "NodeEditorNodes/ControlPartNode.h"
#include "NodeEditorNodes/BearingPartNode.h"
// #include <minwindef.h>
#include "Base/GuidMgr.h"
#include "ControlPart.h"
#include "SpringPart.h"
#include "Engine/Engine.h"

#include "Texture/TextureMgr.h"
#include "BehaviorNode.h"
#include "TriggerNode.h"
#include "NodeEditorNodes/SpinNode.h"
#include "NodeEditorNodes/KeyTriggerNode.h"
#include "Event/EventMgr.h"
#include "BuildingSystem.h"
#include "NodeEditorNodes/DebugBehaviorNode.h"
#include "NodeEditorNodes/VectorNode.h"
#include "NodeEditorNodes/UseNode.h"
#include "NodeEditorNodes/ConstantIntNode.h"
#include "NodeEditorNodes/KeyAnyTriggerNode.h"
#include "NodeEditorNodes/ToggleNode.h"
#include "ThrusterPart.h"
#include "Base/TranslationMgr.h"
#include "NodeEditorNodes/SwitchNode.h"
#include "NodeEditorNodes/ButtonPartNode.h"
#include "NodeEditorNodes/VarNode.h"
#include "NodeEditorNodes/AssignNode.h"
#include "NodeEditorNodes/EqualNode.h"
#include "NodeEditorNodes/IfNode.h"
#include "NodeEditorNodes/PrintNode.h"
#include "NodeEditorNodes/KeyPairTriggerNode.h"
#include "CannonPart.h"

namespace tzw
{
int g_uniqueLinkIndex;
GameNodeEditor::GameNodeEditor()
{
    EventMgr::shared()->addStandaloneEventListener(this);
}

void GameNodeEditor::addNode(GraphNode* newNode)
{
    ++m_revision;
    newNode->setNodeEditor(this);
    m_gameNodes.push_back(newNode);
    if (newNode->getType() == Node_TYPE_TRIGGER)
    {
        m_triggerList.push_back(static_cast<KeyTriggerNode*>(newNode));
    }
    // m_nodeGlobalCount +=1;
    // newNode->m_nodeID = m_nodeGlobalCount;
}

void GameNodeEditor::addNodeInCenter(GraphNode* newNode)
{
    addNode(newNode);
    newNode->m_origin = m_insertPosition;
}

void GameNodeEditor::removeNode(GraphNode* node)
{
    auto it = std::find(m_gameNodes.begin(), m_gameNodes.end(), node);
    if (it == m_gameNodes.end())
        return;
    if (m_selected == node->m_nodeID)
        m_selected = -1;
    if (node->checkOutNodeAttr(m_output))
        m_output = -1;
    m_gameNodes.erase(it);
    removeAllLink(node);
    m_triggerList.erase(std::remove(m_triggerList.begin(), m_triggerList.end(), node), m_triggerList.end());
    ++m_revision;
}

void GameNodeEditor::removeAllLink(GraphNode* node)
{
    for (auto i = m_links.begin(); i != m_links.end();)
    {

        if (node->checkOutNodeAttr(i->InputId) || node->checkInNodeAttr(i->OutputId))
        {
            i = m_links.erase(i);
        }
        else
        {
            ++i;
        }
    }
}

void GameNodeEditor::raiseEventToNode(int startAttr, int endAttr)
{
    GraphNode* startNode = nullptr;
    GraphNode* endNode = nullptr;
    for (auto node : m_gameNodes)
    {
        if (!startNode)
        {
            if (node->checkOutNodeAttr(startAttr))
            {
                startNode = node;
            }
        }
        if (!endNode)
        {
            if (node->checkInNodeAttr(endAttr))
            {
                endNode = node;
            }
        }
        if (endNode && startNode)
        {
            break;
        }
    }

    if (startNode && endNode)
    {
        startNode->onLinkOut(startAttr, endAttr, endNode);
        endNode->onLinkIn(startAttr, endAttr, startNode);
    }
}

void GameNodeEditor::dump(rapidjson::Value& partDocObj, rapidjson::Document::AllocatorType& allocator)
{

    rapidjson::Value NodeGraphObj(rapidjson::kObjectType);

    rapidjson::Value NodeListObj(rapidjson::kArrayType);
    for (auto node : m_gameNodes)
    {
        rapidjson::Value NodeObj(rapidjson::kObjectType);
        auto origin = node->m_origin;
        NodeObj.AddMember("orgin_x", origin.x, allocator);
        NodeObj.AddMember("orgin_y", origin.y, allocator);

        node->dump(NodeObj, allocator);
        NodeListObj.PushBack(NodeObj, allocator);
    }
    NodeGraphObj.AddMember("NodeList", NodeListObj, allocator);

    rapidjson::Value linkListDoc(rapidjson::kArrayType);
    for (auto& m_link : m_links)
    {

        auto startAttr = m_link.InputId;
        auto endAttr = m_link.OutputId;
        GraphNode* startNode = nullptr;
        GraphNode* endNode = nullptr;
        for (auto node : m_gameNodes)
        {
            if (!startNode)
            {
                if (node->checkOutNodeAttr(startAttr))
                {
                    startNode = node;
                }
            }
            if (!endNode)
            {
                if (node->checkInNodeAttr(endAttr))
                {
                    endNode = node;
                }
            }
            if (endNode && startNode)
            {
                break;
            }
        }

        if (startNode && endNode)
        {
            rapidjson::Value linkObj(rapidjson::kObjectType);
            linkObj.AddMember("from", std::string(startNode->getGUID()), allocator);
            linkObj.AddMember("to", std::string(endNode->getGUID()), allocator);
            linkObj.AddMember("fromOutputID", startNode->getOutputAttrLocalIndexByGid(startAttr), allocator);
            linkObj.AddMember("toInputID", endNode->getInputAttrLocalIndexByGid(endAttr), allocator);
            linkListDoc.PushBack(linkObj, allocator);
        }
    }
    NodeGraphObj.AddMember("NodeLinkList", linkListDoc, allocator);
    partDocObj.AddMember("NodeGraph", NodeGraphObj, allocator);
}

void GameNodeEditor::load(rapidjson::Value& NodeGraphObj)
{

    // read node
    auto& NodeList = NodeGraphObj["NodeList"];
    for (unsigned int i = 0; i < NodeList.Size(); i++)
    {
        auto& node = NodeList[i];
        GraphNode* newNode = nullptr;
        // we skip create resource Node, but find exist resource node, and set properly UID
        if (node["NodeType"].GetInt() == Node_TYPE_RES)
        {
            auto resUID = node["ResUID"].GetString();
            auto resType = node["ResType"].GetString();
            auto controlPart = reinterpret_cast<GamePart*>(GUIDMgr::shared()->get(resUID));
            newNode = controlPart ? controlPart->getGraphNode() : nullptr;

            /*
            if(strcmp(resType, "ControlPart") == 0)//ControlPart
            {
                    auto controlPart =
            reinterpret_cast<ControlPart*>(GUIDMgr::shared()->get(resUID)); newNode =
            controlPart ? controlPart->getGraphNode() : nullptr;

            }
            else if(strcmp(resType, "BearPart") == 0)//BearPart
            {
                    auto bearPart =
            reinterpret_cast<BearPart*>(GUIDMgr::shared()->get(resUID)); newNode =
            bearPart->getGraphNode();
            }
            else if(strcmp(resType, "SpringPart") == 0)//SpringPart
            {
                    auto bearPart =
            reinterpret_cast<SpringPart*>(GUIDMgr::shared()->get(resUID)); newNode =
            bearPart->getGraphNode();
            }
            else if(strcmp(resType, "Thruster") == 0)//Thruster
            {
                    auto bearPart =
            reinterpret_cast<ThrusterPart*>(GUIDMgr::shared()->get(resUID)); newNode =
            bearPart->getGraphNode();
            }
            else if(strcmp(resType, "CannonPart") == 0)//Cannon
            {
                    auto bearPart =
            reinterpret_cast<CannonPart*>(GUIDMgr::shared()->get(resUID)); newNode =
            bearPart->getGraphNode();
            }
            */
            if (newNode)
            {
                newNode->setGUID(node["UID"].GetString());
            }
        }
        else // normal logic & function node, we need create here
        {
            auto nodeClass = node["NodeClass"].GetInt();
            newNode = createNodeByClass(nodeClass);
            if (!newNode)
            {
                tlog("[error] unknown graph node class %d", nodeClass);
                continue;
            }
            addNode(newNode);
        }

        if (!newNode)
            continue;
        newNode->load(node);
        // 确保在编辑器里创建过,否则getNodePosition会得到Float_Max很坑爹

        // 设置好位置
    }
    // read link
    auto& linkList = NodeGraphObj["NodeLinkList"];
    for (unsigned int i = 0; i < linkList.Size(); i++)
    {
        auto& linkObj = linkList[i];
        GraphNode* nodeA = reinterpret_cast<GraphNode*>(GUIDMgr::shared()->get(linkObj["from"].GetString()));
        GraphNode* nodeB = reinterpret_cast<GraphNode*>(GUIDMgr::shared()->get(linkObj["to"].GetString()));
        int fromOutputID = linkObj["fromOutputID"].GetInt();
        int toInputID = linkObj["toInputID"].GetInt();
        makeLinkByNode(nodeA, nodeB, fromOutputID, toInputID);
    }
}

void GameNodeEditor::makeLinkByNode(GraphNode* NodeA, GraphNode* NodeB, int indexOfA, int indeOfB)
{
    if (!NodeA || !NodeB || indexOfA < 0 || indeOfB < 0 ||
        static_cast<size_t>(indexOfA) >= NodeA->getOuAttrs().size() ||
        static_cast<size_t>(indeOfB) >= NodeB->getInAttrs().size())
        return;
    ++m_revision;
    int start_attr = NodeA->getOutByIndex(indexOfA)->gID;
    int end_attr = NodeB->getInByIndex(indeOfB)->gID;
    LinkInfo info;
    info.Id = ++g_uniqueLinkIndex;
    info.InputId = start_attr;
    info.OutputId = end_attr;
    m_links.push_back(info);
    raiseEventToNode(start_attr, end_attr);
}
GraphNode* GameNodeEditor::findNode(int nodeID)
{
    for (auto node : m_gameNodes)
    {
        if (nodeID == node->m_nodeID)
        {
            return node;
        }
    }
    return nullptr;
}

bool GameNodeEditor::onKeyPress(int keyCode)
{
    // if(BuildingSystem::shared()->getCurrentControlPart() &&
    // !BuildingSystem::shared()->getCurrentControlPart()->getIsActivate()) return false;
    for (auto trigger : m_triggerList)
    {
        if (trigger->getNodeClass() == Node_CLASS_KEY_TRIGGER ||
            trigger->getNodeClass() == Node_CLASS_KEY_ANY_TRIGGER ||
            trigger->getNodeClass() == Node_CLASS_KEY_PAIR)
        {

            static_cast<TriggerNode*>(trigger)->handleKeyPress(keyCode);
        }
    }
    while (!m_rt_exe_chain.empty())
    {
        auto node = m_rt_exe_chain.front();
        m_rt_exe_chain.pop();
        node->execute();
        node->handleExeOut();
    }
    return false;
}

bool GameNodeEditor::onKeyRelease(int keyCode)
{
    // if(BuildingSystem::shared()->getCurrentControlPart() &&
    // !BuildingSystem::shared()->getCurrentControlPart()->getIsActivate()) return false;
    for (auto trigger : m_triggerList)
    {
        if (trigger->getNodeClass() == Node_CLASS_KEY_TRIGGER ||
            trigger->getNodeClass() == Node_CLASS_KEY_ANY_TRIGGER ||
            trigger->getNodeClass() == Node_CLASS_KEY_PAIR)
        {
            static_cast<TriggerNode*>(trigger)->handleKeyRelease(keyCode);
        }
    }
    while (!m_rt_exe_chain.empty())
    {
        auto node = m_rt_exe_chain.front();
        m_rt_exe_chain.pop();
        node->execute();
        node->handleExeOut();
    }
    return false;
}

void GameNodeEditor::findNodeLinksToAttr(NodeAttr* attr, std::vector<GraphNode*>& nodeList)
{
    for (auto link : m_links)
    {
        if (link.InputId == attr->gID)
        {
            nodeList.push_back(findNodeByAttrGid(link.OutputId));
        }
    }
}

GraphNode* GameNodeEditor::findNodeByAttr(NodeAttr* attr)
{
    for (auto node : m_gameNodes)
    {
        if (node->getAttrByGid(attr->gID))
        {
            return node;
        }
    }
    return nullptr;
}

GraphNode* GameNodeEditor::findNodeByAttrGid(unsigned gid)
{
    for (auto node : m_gameNodes)
    {
        if (node->getAttrByGid(gid))
        {
            return node;
        }
    }
    return nullptr;
}

GraphNode* GameNodeEditor::findNodeLinksFromAttr(NodeAttr* attr)
{
    for (auto link : m_links)
    {
        if (link.OutputId == attr->gID)
        {
            return findNodeByAttrGid(link.InputId);
        }
    }
    return nullptr;
}

NodeAttr* GameNodeEditor::findAttrLinksFromAttr(NodeAttr* attr)
{
    for (auto link : m_links)
    {
        if (link.OutputId == attr->gID)
        {
            return findAttr(link.InputId);
        }
    }
    return nullptr;
}

std::vector<NodeAttr*> GameNodeEditor::findAllAttrLinksFromAttr(NodeAttr* attr)
{
    std::vector<NodeAttr*> attrList;
    for (auto link : m_links)
    {
        if (link.OutputId == attr->gID)
        {
            attrList.push_back(findAttr(link.InputId));
        }
    }
    return attrList;
}

void GameNodeEditor::pushToStack(GraphNode* node)
{
    m_rt_exe_chain.push(node);
}

void GameNodeEditor::clearAll()
{

    for (auto node : m_gameNodes)
    {
        // res Node will be deleted by its own parent
        if (node->getType() == Node_TYPE_RES)
            continue;
        delete node;
    }
    ++m_revision;
    m_output = m_selected = -1;
    m_gameNodes.clear();
    m_links.clear();
    m_triggerList.clear();
}

void GameNodeEditor::onPressButtonNode(GraphNode* buttonNode)
{
    if (buttonNode->getNodeClass() == Node_CLASS_Button)
    {
        static_cast<ButtonPartNode*>(buttonNode)->triggerPress();
    }
    while (!m_rt_exe_chain.empty())
    {
        auto node = m_rt_exe_chain.front();
        m_rt_exe_chain.pop();
        node->execute();
        node->handleExeOut();
    }
}

void GameNodeEditor::onReleaseButtonNode(GraphNode* buttonNode)
{
    if (buttonNode->getNodeClass() == Node_CLASS_Button)
    {
        static_cast<ButtonPartNode*>(buttonNode)->triggerRelease();
    }
    while (!m_rt_exe_chain.empty())
    {
        auto node = m_rt_exe_chain.front();
        m_rt_exe_chain.pop();
        node->execute();
        node->handleExeOut();
    }
}

void GameNodeEditor::onReleaseSwitchNode(GraphNode* buttonNode)
{
    if (buttonNode->getNodeClass() == Node_CLASS_SWITCH)
    {
        static_cast<SwitchNode*>(buttonNode)->triggerRelease();
    }
    while (!m_rt_exe_chain.empty())
    {
        auto node = m_rt_exe_chain.front();
        m_rt_exe_chain.pop();
        node->execute();
        node->handleExeOut();
    }
}

GraphNode* GameNodeEditor::createNodeByClass(int classID)
{
    GraphNode* newNode = nullptr;
    switch (classID)
    {
    case Node_CLASS_KEY_TRIGGER:
        newNode = new KeyTriggerNode();
        break;
    case Node_CLASS_KEY_ANY_TRIGGER:
        newNode = new KeyAnyTriggerNode();
        break;
    case Node_CLASS_SPIN:
        newNode = new SpinNode();
        break;
    case Node_CLASS_VECTOR:
        newNode = new VectorNode();
        break;
    case Node_CLASS_USE:
        newNode = new UseNode();
        break;
    case Node_CLASS_CONSTANT_INT:
        newNode = new ConstantIntNode();
        break;
    case Node_CLASS_TOGGLE:
        newNode = new ToggleNode();
        break;
    case Node_CLASS_VAR:
        newNode = new VarNode();
        break;
    case Node_CLASS_ASSIGN:
        newNode = new AssignNode();
        break;
    case Node_CLASS_EQUAL:
        newNode = new EqualNode();
        break;
    case Node_CLASS_IF:
        newNode = new IfNode();
        break;
    case Node_CLASS_PRINT:
        newNode = new PrintNode();
        break;
    case Node_CLASS_KEY_PAIR:
        newNode = new KeyPairTriggerNode();
        break;
    }
    if (newNode)
    {
        newNode->loadInfo(classID);
    }
    return newNode;
}

void GameNodeEditor::connectOutputTo(NodeAttr& input)
{
    auto* out = findAttr(m_output);
    if (!out || out->m_parent == input.m_parent || out->dataType != input.dataType)
        return;
    for (const auto& link : m_links)
        if (link.InputId == out->gID && link.OutputId == input.gID)
            return;
    makeLinkByNode(out->m_parent, input.m_parent, out->m_parent->getOutputAttrLocalIndexByGid(out->gID),
                   input.m_parent->getInputAttrLocalIndexByGid(input.gID));
    m_output = -1;
}
void GameNodeEditor::fields(GUIWindow& f)
{
    f.addNote(u8"拖动节点移动，拖动输出到输入连线。\n拖动空白处平移，滚轮缩放。");
    std::vector<GUIChoice> classes;
    for (int i = Node_CLASS_WTF + 1; i < NODE_CLASS_VOID; ++i)
    {
        auto* info = GraphNodeInfoMgr::shared()->get(i);
        if (info && info->m_type != Node_TYPE_RES)
            classes.push_back({std::to_string(i), info->m_title, [this, i]
                               {
                                   if (auto* node = createNodeByClass(i))
                                   {
                                       addNodeInCenter(node);
                                       m_selected = node->m_nodeID;
                                   }
                               }});
    }
    f.addDropDown("new", u8"添加节点", std::move(classes), std::string{});
    if (m_copyClass != Node_CLASS_WTF)
        f.addButton("paste", u8"粘贴节点",
                    [this]
                    {
                        if (auto* n = createNodeByClass(m_copyClass))
                        {
                            addNodeInCenter(n);
                            m_selected = n->m_nodeID;
                        }
                    });
    std::vector<GUIChoice> nodes;
    for (auto* node : m_gameNodes)
    {
        auto id = node->m_nodeID;
        nodes.push_back(
            {std::to_string(id), node->name + "   #" + std::to_string(id), [this, id] { m_selected = id; }});
    }
    f.addList("nodes", std::move(nodes), std::to_string(m_selected));
    auto* node = findNode(m_selected);
    if (!node)
        return;
    const std::string prefix = std::to_string(node->m_nodeID) + "/";
    f.addNote(node->name);
    f.addButton("clear", u8"取消选择",
                [this]
                {
                    m_selected = -1;
                    m_output = -1;
                });
    if (node->getType() != Node_TYPE_RES)
    {
        f.addButton(prefix + "copy", u8"复制", [this, node] { m_copyClass = node->getNodeClass(); });
        f.addButton(prefix + "remove", u8"删除节点",
                    [this, node]
                    {
                        removeNode(node);
                        m_selected = -1;
                        m_output = -1;
                    });
    }
    node->inspectionFields(f);
    std::vector<GUIChoice> outputs;
    for (auto* pin : node->getOuAttrs())
        outputs.push_back(
            {std::to_string(pin->gID), u8"输出   " + pin->m_name, [this, id = pin->gID] { m_output = id; }});
    f.addList("outputs", std::move(outputs), std::to_string(m_output));
    for (auto* pin : node->getInAttrs())
    {
        auto* output = findAttr(m_output);
        auto& connect = f.addButton("in/" + std::to_string(pin->gID), u8"输入   " + pin->m_name,
                                 [this, pin] { connectOutputTo(*pin); });
        connect.setEnable(output && output->m_parent != node && output->dataType == pin->dataType);
        if (findAttrLinksFromAttr(pin))
            continue;
        auto key = "default/" + std::to_string(pin->gID);
        switch (pin->acceptValueType)
        {
        case NodeAttr::AcceptValueType::INT:
            f.addInteger(key, pin->m_name, pin->m_localAttrValue.getInt(),
                      [pin](int v) { pin->m_localAttrValue.setInt(v); });
            break;
        case NodeAttr::AcceptValueType::FLOAT:
            f.addNumber(key, pin->m_name, pin->m_localAttrValue.getFloat(),
                     [pin](float v) { pin->m_localAttrValue.setFloat(v); });
            break;
        case NodeAttr::AcceptValueType::STRING:
            f.addTextInput(key, pin->m_name, pin->m_localAttrValue.getStr(),
                   [pin](const std::string& v) { pin->m_localAttrValue.setString(v); });
            break;
        case NodeAttr::AcceptValueType::SIGNAL:
            f.addSlider(
                key, pin->m_name, float(pin->m_localAttrValue.getInt()), -1, 1,
                [pin](float v) { pin->m_localAttrValue.setInt(int(std::round(v))); }, 0);
            break;
        default:
            break;
        }
    }
    for (const auto& link : m_links)
    {
        auto* from = findAttr(link.InputId);
        auto* to = findAttr(link.OutputId);
        if (!from || !to || (from->m_parent != node && to->m_parent != node))
            continue;
        f.addButton("unlink/" + std::to_string(link.Id),
                 u8"断开   " + from->m_parent->name + "." + from->m_name + " → " + to->m_parent->name + "." +
                     to->m_name,
                 [this, id = link.Id]
                 {
                     ++m_revision;
                     m_links.erase(std::remove_if(m_links.begin(), m_links.end(),
                                                  [id](const LinkInfo& l) { return l.Id == id; }),
                                   m_links.end());
                 });
    }
}
NodeAttr* GameNodeEditor::findAttr(int attrID)
{
    for (auto node : m_gameNodes)
    {
        auto attr = node->getAttrByGid(attrID);
        if (attr)
        {
            return attr;
        }
    }
    return nullptr;
}
}
