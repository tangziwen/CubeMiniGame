#pragma once

#include "Math/Ray.h"
#include "rapidjson/document.h"
#include <map>
#include <string>
#include <vector>

namespace tzw
{
class RailSystem;
struct SceneryPose
{
    vec3 position;
    float yaw = 0;
    vec3 transform(vec3 point) const;
    SceneryPose compose(SceneryPose local) const;
    SceneryPose relativeTo(SceneryPose origin) const;
};

struct ScenerySocket
{
    std::string type, mate;
    SceneryPose pose;
    bool matches(const ScenerySocket& other) const { return mate == other.type && type == other.mate; }
};

struct SceneryPiece
{
    std::string shape;
    vec3 size, center;
    vec3 color{1.f};
    std::string model;
};

struct SceneryMember
{
    std::string definition;
    SceneryPose local;
};

enum class SceneryCategory { Basic, Structure, Foundation, Decoration, Station, Prefab };

struct SceneryDefinition
{
    std::string id, name;
    int icon = 2;
    SceneryCategory category = SceneryCategory::Basic;
    bool prop = false;
    bool groupStarter = false;
    bool trackKit = false;
    float halfLength = 0;
    std::vector<float> stationEdges;
    bool stationPart() const { return category == SceneryCategory::Station || !stationEdges.empty(); }
    std::vector<SceneryPiece> pieces;
    std::vector<ScenerySocket> sockets;
    std::vector<SceneryMember> members;
    bool isTemplate() const { return !members.empty(); }
};

struct SceneryNode
{
    int id = 0, parent = 0;
    std::string definition, name;
    SceneryPose local;
    int material = 0, tint = 0;
    bool station = false;
    bool isGroup() const { return definition.empty(); }
};

enum class SceneryConflict { None, Overlap, Track, Connected };

class ScenerySystem
{
  public:
    static constexpr int MaterialCount = 4, TintCount = 6;
    bool loadCatalog(const rapidjson::Value& data);
    const std::vector<SceneryDefinition>& catalog() const { return m_catalog; }
    const SceneryDefinition* findDefinition(const std::string& id) const;
    const SceneryNode* find(int id) const;
    const std::map<int, SceneryNode>& nodes() const { return m_nodes; }
    unsigned revision() const { return m_revision; }
    SceneryPose worldPose(int id) const;
    int resolveTarget(int leaf, int context) const;
    int pick(const Ray& ray, float& distance, int ignore = 0, int moving = 0) const;
    bool socketOccupied(int owner, const ScenerySocket& target, vec3 position, int moving = 0) const;
    SceneryConflict placementConflict(const SceneryDefinition& def, SceneryPose pose) const;
    SceneryConflict transformConflict(int source, SceneryPose pose, bool copy) const;
    std::vector<bool> blockedPlacements(const SceneryDefinition& def, const std::vector<SceneryPose>& poses) const;
    int childCount(int group) const;
    int place(const std::string& definition, int parent, SceneryPose world, int material = 0, int tint = 0);
    int createGroup(int member);
    bool makeStation(int group);
    int nearbyStation(SceneryPose pose) const;
    int adjacentGroup(const SceneryDefinition& def, SceneryPose pose) const;
    bool snapRailEnd(vec3& hit, const vec3* start) const;
    void bindRail(RailSystem* rail) { m_rail = rail; }
    RailSystem* rail() const { return m_rail; }
    bool joinGroup(int member, int group);
    bool detach(int member, int group);
    bool ungroup(int group);
    int duplicate(int id, vec3 offset);
    bool remove(int id);
    bool canMove(int id) const;
    bool setPose(int id, SceneryPose local);
    bool setPivot(int group, vec3 world);
    bool rename(int id, const std::string& name);
    void serialize(rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) const;
    bool unserialize(const rapidjson::Value& data);

  private:
    std::string stationName(int id) const;
    int insert(SceneryNode node);
    std::vector<SceneryDefinition> m_catalog;
    std::map<int, SceneryNode> m_nodes;
    RailSystem* m_rail = nullptr;
    int m_nextId = 1;
    unsigned m_revision = 0;
};
}
