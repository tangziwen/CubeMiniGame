#pragma once
#include "Event/Event.h"
#include "GraphNode.h"
#include "rapidjson/document.h"
#include "Base/GuidObj.h"
#include "TriggerNode.h"
#include <queue>
#include "2D/GUITitledFrame.h"
namespace tzw
{

struct LinkInfo
{
    int Id;
    int InputId;
    int OutputId;
};

class GameNodeEditor : public EventListener
{
public:
    GameNodeEditor();
    friend class NodeGraphCanvas;
    void connectOutputTo(NodeAttr& input);
    void fields(GUIWindow& fields);

    void addNode(GraphNode* newNode);
    void addNodeInCenter(GraphNode* newNode);
    void removeNode(GraphNode* node);
    void removeAllLink(GraphNode* node);
    void raiseEventToNode(int startAttr, int endAttr);
    void dump(rapidjson::Value& partDocObj, rapidjson::Document::AllocatorType& allocator);
    void load(rapidjson::Value& partDocObj);
    int getNodeIdByNode(GraphNode* node);
    void makeLinkByNode(GraphNode* NodeA, GraphNode* NodeB, int indexOfA, int indeOfB);

    NodeAttr* findAttr(int attrID);

    GraphNode* findNode(int nodeID);
    bool onKeyPress(int keyCode) override;
    bool onKeyRelease(int keyCode) override;
    void findNodeLinksToAttr(NodeAttr* attr, std::vector<GraphNode*>& nodeList);
    GraphNode* findNodeByAttr(NodeAttr* attr);
    GraphNode* findNodeByAttrGid(unsigned int gid);
    GraphNode* findNodeLinksFromAttr(NodeAttr* attr);
    NodeAttr* findAttrLinksFromAttr(NodeAttr* attr);
    std::vector<NodeAttr*> findAllAttrLinksFromAttr(NodeAttr* attr);
    void pushToStack(GraphNode* node);
    void clearAll();

    void onPressButtonNode(GraphNode* buttonNode);
    void onReleaseButtonNode(GraphNode* buttonNode);
    void onReleaseSwitchNode(GraphNode* buttonNode);
    GraphNode* createNodeByClass(int classID);

protected:
    int m_selected = -1, m_output = -1, m_copyClass = Node_CLASS_WTF;
    unsigned m_revision = 0;
    vec2 m_insertPosition{50, 50};
    std::queue<GraphNode*> m_rt_exe_chain;
    std::vector<GraphNode*> m_gameNodes;
    std::vector<LinkInfo> m_links;
    std::vector<TriggerNode*> m_triggerList;
};
}
