#include "RailSystem.h"
#include "CubeGame/ScenerySystem.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace tzw
{
namespace
{
constexpr float Epsilon = .015f;

struct Frontage
{
    vec3 a, b;
    int member = 0, edge = 0;
};

struct Run
{
    std::vector<StationSpan> spans;
    std::vector<std::pair<int, int>> sources;
};

float along(vec3 p, vec3 origin, vec3 axis)
{
    return vec3::DotProduct(p - origin, axis);
}

// Reject a tangent contact on a bend, even when a short platform happens to fit near the midpoint.
bool straight(const RailSegment &segment)
{
    const vec3 chord = segment.spline.end() - segment.spline.start();
    const float length = chord.length();
    if (length < Epsilon || std::abs(chord.y) > length * .035f)
        return false;
    const vec3 direction = chord / length;
    for (float t : {0.f, .25f, .5f, .75f, 1.f})
        if (vec3::DotProduct(direction, segment.tangentByDistance(segment.cachedLength * t)) < .99996f)
            return false;
    return true;
}

// Work in the physical overlap, including when a platform straddles a split.
bool covered(const Frontage &edge, const RailSegment &segment, StationSpan &span)
{
    const auto &a = segment.spline.start();
    const auto &b = segment.spline.end();
    // Straight segments have a tight chord bound. Reject distant pairs before spline sampling.
    auto separated = [](float x, float y, float u, float v)
    { return std::min(x, y) > std::max(u, v) + .15f || std::max(x, y) < std::min(u, v) - .15f; };
    if (separated(a.x, b.x, edge.a.x, edge.b.x) || separated(a.z, b.z, edge.a.z, edge.b.z) ||
        separated(a.y, b.y, edge.a.y, edge.b.y))
        return false;
    if (!straight(segment))
        return false;
    const float length = edge.a.distance(edge.b);
    const vec3 axis = (edge.b - edge.a) / length;
    const float first = segment.spline.nearestPoint(edge.a).distanceOnSpline;
    const float last = segment.spline.nearestPoint(edge.b).distanceOnSpline;
    if (std::abs(first - last) < Epsilon)
        return false;
    for (float d : {first, (first + last) * .5f, last})
    {
        const vec3 p = segment.positionByDistance(d);
        const vec3 q = edge.a + axis * std::clamp(along(p, edge.a, axis), 0.f, length);
        if (std::abs(p.y - q.y) > .12f || p.distance(q) > .14f ||
            std::abs(vec3::DotProduct(axis, segment.tangentByDistance(d))) < .9994f)
            return false;
    }
    span = {segment.id, std::min(first, last), std::max(first, last)};
    return true;
}

bool overlaps(const StationSpan &a, const StationSpan &b)
{
    return a.segmentId == b.segmentId && std::min(std::max(a.begin, a.end), std::max(b.begin, b.end)) >
                                             std::max(std::min(a.begin, a.end), std::min(b.begin, b.end)) + Epsilon;
}

void reverseRun(Run &run)
{
    std::reverse(run.spans.begin(), run.spans.end());
    for (auto &span : run.spans)
        std::swap(span.begin, span.end);
}

int endNode(const RailNetwork &net, const StationSpan &span, float d)
{
    const auto *segment = net.segment(span.segmentId);
    if (d <= Epsilon)
        return segment->startNode;
    return d >= segment->cachedLength - Epsilon ? segment->endNode : InvalidRailNodeId;
}

// Join already covered spans only. Never walk the track graph looking for more spans.
bool appendConnected(const RailNetwork &net, Run &a, Run &b)
{
    for (int i = 0; i < 4; ++i)
    {
        auto &left = a.spans.back();
        auto &right = b.spans.front();
        const int node = endNode(net, left, left.end);
        if (node != InvalidRailNodeId && node == endNode(net, right, right.begin))
        {
            vec3 u = net.segment(left.segmentId)->tangentByDistance(left.end);
            vec3 v = net.segment(right.segmentId)->tangentByDistance(right.begin);
            if ((left.begin > left.end) != (right.begin > right.end))
                v = v * -1.f;
            if (vec3::DotProduct(u, v) > .94f)
            {
                a.spans.insert(a.spans.end(), b.spans.begin(), b.spans.end());
                a.sources.insert(a.sources.end(), b.sources.begin(), b.sources.end());
                return true;
            }
        }
        reverseRun(i % 2 ? a : b);
    }
    return false;
}

std::vector<Run> collectRuns(const RailNetwork &net, const std::vector<Frontage> &edges,
                             const std::vector<StationSpan> &claimed)
{
    std::vector<Run> pieces, runs;
    for (const auto &edge : edges)
    {
        for (const auto &[id, segment] : net.segments())
        {
            StationSpan span;
            if (!covered(edge, segment, span))
                continue;
            std::vector<StationSpan> available{span};
            for (const auto &taken : claimed)
            {
                if (taken.segmentId != id)
                    continue;
                const float low = std::min(taken.begin, taken.end), high = std::max(taken.begin, taken.end);
                for (int i = int(available.size()) - 1; i >= 0; --i)
                {
                    const auto part = available[i];
                    if (!overlaps(taken, part))
                        continue;
                    available.erase(available.begin() + i);
                    if (low > part.begin + Epsilon)
                        available.push_back({id, part.begin, low});
                    if (high < part.end - Epsilon)
                        available.push_back({id, high, part.end});
                }
            }
            for (auto part : available)
                pieces.push_back({{part}, {{edge.member, edge.edge}}});
        }
    }
    std::sort(pieces.begin(), pieces.end(),
              [](const Run &a, const Run &b)
              {
                  const auto &x = a.spans.front();
                  const auto &y = b.spans.front();
                  return std::tie(x.segmentId, x.begin, a.sources) < std::tie(y.segmentId, y.begin, b.sources);
              });
    for (const auto &part : pieces)
    {
        const auto &next = part.spans.front();
        if (!runs.empty() && runs.back().spans.back().segmentId == next.segmentId &&
            next.begin <= runs.back().spans.back().end + Epsilon)
        {
            auto &run = runs.back();
            run.spans.back().end = std::max(run.spans.back().end, next.end);
            run.sources.push_back(part.sources.front());
        }
        else
            runs.push_back(part);
    }
    for (size_t i = 0; i < runs.size(); ++i)
        for (size_t j = i + 1; j < runs.size();)
            if (appendConnected(net, runs[i], runs[j]))
            {
                runs.erase(runs.begin() + j);
                j = i + 1;
            }
            else
                ++j;
    return runs;
}

void locateStop(RailPlatform &track, RailAnchorManager &anchors)
{
    if (track.spans.empty())
    {
        anchors.deleteAnchor(track.anchorId);
        track.anchorId = InvalidRailAnchorId;
        return;
    }
    float distance = track.length() * track.stopRatio;
    for (auto &span : track.spans)
    {
        const float length = std::abs(span.end - span.begin);
        if (distance <= length || &span == &track.spans.back())
        {
            const RailTrackLocation loc{span.segmentId,
                                        span.begin + std::copysign(std::min(length, distance), span.end - span.begin)};
            if (auto *anchor = anchors.anchor(track.anchorId))
                anchor->location = loc;
            else
                track.anchorId = anchors.createAnchor(loc);
            return;
        }
        distance -= length;
    }
}
}

void RailSystem::bindScenery(ScenerySystem *scenery)
{
    m_scenery = scenery;
    m_buildTool.setScenery(scenery);
    if (scenery)
        scenery->bindRail(this);
    m_lastScene = ~0u;
}

void RailSystem::syncStations(bool force)
{
    if (!m_scenery || (!force && m_lastScene == m_scenery->revision() && m_lastNetwork == m_network.revision()))
        return;
    const bool networkChanged = m_lastNetwork != m_network.revision();
    m_lastScene = m_scenery->revision();
    m_lastNetwork = m_network.revision();
    std::map<int, std::vector<Frontage>> edges;
    for (const auto &[id, node] : m_scenery->nodes())
    {
        if (!node.parent || !m_scenery->find(node.parent)->station)
            continue;
        auto &stationEdges = edges[node.parent];
        const auto *def = m_scenery->findDefinition(node.definition);
        const auto pose = m_scenery->worldPose(id);
        for (int i = 0; i < int(def->stationEdges.size()); ++i)
        {
            const float z = def->stationEdges[i];
            stationEdges.push_back(
                {pose.transform({-def->halfLength, 0, z}), pose.transform({def->halfLength, 0, z}), id, i});
        }
    }
    std::vector<int> stale;
    std::vector<StationSpan> claimed;
    for (const auto &st : m_stationManager.stations())
        if (st.groupId && !edges.count(st.groupId))
            stale.push_back(st.id);
    if (edges.empty() && stale.empty())
        return;
    for (auto id : stale)
        eraseStation(id);
    // Explicitly included tracks reserve only their recorded interval, regardless of station creation order.
    for (const auto &track : m_stationManager.platforms())
        if (track.manual)
            claimed.insert(claimed.end(), track.spans.begin(), track.spans.end());
    for (const auto &[group, frontages] : edges)
    {
        const auto &name = m_scenery->find(group)->name;
        auto *station = m_stationManager.forGroup(group);
        if (!station)
            station = &m_stationManager.addGroup(group, name);
        station->name = name;
        station->groupPosition = m_scenery->worldPose(group).position;
        for (int id : station->platforms)
        {
            auto *track = m_stationManager.platform(id);
            if (!track || !track->manual)
                continue;
            auto &spans = track->spans;
            spans.erase(std::remove_if(spans.begin(), spans.end(),
                                       [this](const StationSpan &span) { return !m_network.segment(span.segmentId); }),
                        spans.end());
            locateStop(*track, m_anchorManager);
        }
        auto runs = collectRuns(m_network, frontages, claimed);
        std::set<int> used;
        for (auto &run : runs)
        {
            RailPlatform *track = nullptr;
            int score = 0;
            for (int id : station->platforms)
            {
                auto *candidate = m_stationManager.platform(id);
                if (!candidate || candidate->manual || used.count(id))
                    continue;
                int match = std::find(run.sources.begin(), run.sources.end(),
                                      std::make_pair(candidate->edgeMember, candidate->edgeIndex)) != run.sources.end()
                                ? 2
                                : 0;
                for (const auto &span : candidate->spans)
                    if (std::any_of(run.spans.begin(), run.spans.end(), [&](auto s) { return overlaps(span, s); }))
                        match = std::max(match, 1);
                if (match > score)
                {
                    track = candidate;
                    score = match;
                }
            }
            if (!track)
                track = &m_stationManager.addTrack(*station);
            used.insert(track->id);
            if (score < 2)
            {
                track->edgeMember = run.sources.front().first;
                track->edgeIndex = run.sources.front().second;
            }
            // Keep the stopping percentage relative to the platform orientation across splits.
            const auto pose = m_scenery->worldPose(track->edgeMember);
            const auto &span = run.spans.front();
            const vec3 tangent = m_network.segment(span.segmentId)->tangentByDistance(span.begin);
            if ((vec3::DotProduct(tangent, pose.transform({1, 0, 0}) - pose.position) < 0) != (span.end < span.begin))
                reverseRun(run);
            track->spans = run.spans;
            claimed.insert(claimed.end(), run.spans.begin(), run.spans.end());
            locateStop(*track, m_anchorManager);
        }
        for (int id : station->platforms)
            if (auto *track = m_stationManager.platform(id); track && !track->manual && !used.count(id))
            {
                track->spans.clear();
                locateStop(*track, m_anchorManager);
            }
    }
    ++m_stationRevision;
    if (networkChanged)
        markVisualDirty();
    rebuildAllRailLines();
}

bool RailSystem::canIncludeTrack(int group, RailSegmentId segmentId) const
{
    if (!m_stationManager.forGroup(group) || !m_network.segment(segmentId))
        return false;
    for (const auto &track : m_stationManager.platforms())
        for (const auto &span : track.spans)
            if (span.segmentId == segmentId)
                return false;
    return true;
}

bool RailSystem::includeTrack(int group, RailSegmentId segmentId)
{
    if (!canIncludeTrack(group, segmentId))
        return false;
    const auto *segment = m_network.segment(segmentId);
    auto &track = m_stationManager.addTrack(*m_stationManager.forGroup(group));
    track.manual = true;
    track.spans.push_back({segmentId, 0, segment->cachedLength});
    syncStations(true);
    return true;
}

bool RailSystem::alignPlatform(const SceneryDefinition &def, SceneryPose &pose) const
{
    constexpr float reach = .48f;
    float best = reach;
    SceneryPose result = pose;
    for (float z : def.stationEdges)
    {
        const vec3 center = pose.transform({0, 0, z});
        for (const auto &[id, segment] : m_network.segments())
        {
            if (!straight(segment))
                continue;
            const auto hit = segment.spline.nearestPoint(center);
            if (hit.distanceToPoint >= best || std::abs(hit.position.y - center.y) > .23f)
                continue;
            const vec3 t = segment.tangentByDistance(hit.distanceOnSpline);
            float yaw = std::atan2(-t.z, t.x) * 57.2957795f;
            yaw += std::round((pose.yaw - yaw) / 180.f) * 180.f;
            if (std::abs(yaw - pose.yaw) > 20.f)
                continue;
            // Translation perpendicular to the track only. Do not pull a separated end along the axis.
            const vec3 dir = SceneryPose{{}, yaw}.transform({1, 0, 0});
            const vec3 projected = hit.position + dir * vec3::DotProduct(center - hit.position, dir);
            vec3 anchor = projected;
            if (std::abs(segment.cachedLength - 2 * def.halfLength) < Epsilon &&
                std::abs(hit.distanceOnSpline - def.halfLength) < .24f)
                anchor = segment.positionByDistance(segment.cachedLength * .5f);
            const SceneryPose aligned{anchor - SceneryPose{{}, yaw}.transform({0, 0, z}), yaw};
            StationSpan span;
            Frontage edge{aligned.transform({-def.halfLength, 0, z}), aligned.transform({def.halfLength, 0, z})};
            if (!covered(edge, segment, span) || span.end - span.begin < std::min(.25f, segment.cachedLength * .9f))
                continue;
            bool close = true;
            for (float x : {-def.halfLength, 0.f, def.halfLength})
                if (aligned.transform({x, 0, z}).distance(pose.transform({x, 0, z})) > .62f)
                    close = false;
            if (close)
            {
                best = hit.distanceToPoint;
                result = aligned;
            }
        }
    }
    pose = result;
    return best < reach;
}

bool RailSystem::planStationModule(const SceneryDefinition &def, const SceneryPose &pose, bool commit)
{
    if (!def.trackKit)
        return true;
    std::vector<std::pair<vec3, vec3>> missing;
    for (float z : def.stationEdges)
    {
        const Frontage edge{pose.transform({-def.halfLength, 0, z}), pose.transform({def.halfLength, 0, z})};
        const float length = edge.a.distance(edge.b);
        const vec3 axis = (edge.b - edge.a) / length;
        std::vector<std::pair<float, float>> intervals;
        for (const auto &[id, seg] : m_network.segments())
        {
            StationSpan span;
            if (covered(edge, seg, span))
            {
                float a = along(seg.positionByDistance(span.begin), edge.a, axis);
                float b = along(seg.positionByDistance(span.end), edge.a, axis);
                intervals.emplace_back(std::min(a, b), std::max(a, b));
                continue;
            }
        }
        std::sort(intervals.begin(), intervals.end());
        float start = 0;
        intervals.emplace_back(length, length);
        for (auto [a, b] : intervals)
        {
            if (a > start + Epsilon)
            {
                vec3 p = edge.a + axis * start, q = edge.a + axis * a;
                for (auto *v : {&p, &q})
                    if (auto *node = m_network.node(m_network.findNearestNode(*v, .31f).nodeId))
                        *v = node->position;
                if (p.distance(q) < .05f)
                    return false;
                // Check only newly built portions. A turnout beside an existing track is not a conflict.
                for (float d = start + .15f; d < a; d += .2f)
                {
                    const auto hit = m_network.findNearestSegment(edge.a + axis * d, .55f);
                    const auto *seg = m_network.segment(hit.segmentId);
                    if (seg && hit.distanceOnSegment > .01f && hit.distanceOnSegment < seg->cachedLength - .01f)
                        return false;
                }
                missing.emplace_back(p, q);
            }
            start = std::max(start, b);
        }
    }
    if (!commit || missing.empty())
        return true;
    auto nodeAt = [&](vec3 point)
    {
        const auto pick = m_network.findNearestNode(point, .01f);
        return pick.nodeId != InvalidRailNodeId ? pick.nodeId : m_network.createNode(point);
    };
    for (const auto &[a, b] : missing)
    {
        const auto from = nodeAt(a);
        const auto to = nodeAt(b);
        m_network.createSegmentWithTangents(from, to, b - a, b - a);
    }
    markVisualDirty();
    return true;
}

bool RailSystem::isolatedStation(int group) const
{
    const auto *station = m_stationManager.forGroup(group);
    if (!station)
        return true;
    std::set<int> owned;
    for (int id : station->platforms)
    {
        const auto *track = m_stationManager.platform(id);
        if (!track)
            continue;
        for (const auto &span : track->spans)
        {
            const auto *seg = m_network.segment(span.segmentId);
            if (!seg || std::min(span.begin, span.end) > Epsilon ||
                std::max(span.begin, span.end) < seg->cachedLength - Epsilon)
                return false;
            owned.insert(span.segmentId);
        }
    }
    for (int id : owned)
    {
        const auto *seg = m_network.segment(id);
        for (int node : {seg->startNode, seg->endNode})
            for (int neighbor : m_network.node(node)->segments)
                if (!owned.count(neighbor))
                    return false;
    }
    return true;
}

bool RailSystem::moveStationTracks(int group, const SceneryPose &from, const SceneryPose &to)
{
    syncStations();
    if (!isolatedStation(group))
        return false;
    auto *station = m_stationManager.forGroup(group);
    if (!station)
        return true;
    const SceneryPose rotation{{}, to.yaw - from.yaw};
    std::set<int> moved;
    for (int id : station->platforms)
    {
        const auto *track = m_stationManager.platform(id);
        if (!track)
            continue;
        for (const auto &span : track->spans)
        {
            auto *seg = m_network.segment(span.segmentId);
            for (int nodeId : {seg->startNode, seg->endNode})
                if (moved.insert(nodeId).second)
                {
                    auto *node = m_network.node(nodeId);
                    node->position = to.position + rotation.transform(node->position - from.position);
                    node->preferredTangent = rotation.transform(node->preferredTangent);
                }
            seg->startTangent = rotation.transform(seg->startTangent);
            seg->endTangent = rotation.transform(seg->endTangent);
            seg->spline.configure(m_network.node(seg->startNode)->position, m_network.node(seg->endNode)->position,
                                  seg->startTangent, seg->endTangent);
            seg->cachedLength = seg->spline.length();
        }
    }
    if (!moved.empty())
        markVisualDirty();
    return true;
}

bool RailSystem::removeStationTracks(int group)
{
    syncStations();
    const auto *station = m_stationManager.forGroup(group);
    if (!station || !isolatedStation(group))
        return false;
    std::set<int> ids;
    for (auto id : station->platforms)
        if (const auto *track = m_stationManager.platform(id))
            for (const auto &span : track->spans)
                ids.insert(span.segmentId);
    for (int id : ids)
        deleteTrack(id);
    return m_scenery->remove(group);
}

bool RailSystem::canCopyStationTracks(int group, vec3 offset) const
{
    const auto *station = m_stationManager.forGroup(group);
    if (!station)
        return true;
    for (int id : station->platforms)
    {
        const auto *track = m_stationManager.platform(id);
        if (!track)
            continue;
        for (auto span : track->spans)
        {
            const auto *seg = m_network.segment(span.segmentId);
            if (!seg)
                return false;
            for (float k : {.2f, .5f, .8f})
                if (m_network
                        .findNearestSegment(seg->positionByDistance(span.begin + (span.end - span.begin) * k) + offset,
                                            .3f)
                        .segmentId != InvalidRailSegmentId)
                    return false;
        }
    }
    return true;
}

bool RailSystem::copyStationTracks(int group, int copy, vec3 offset)
{
    const auto *station = m_stationManager.forGroup(group);
    if (!station)
        return true;
    if (!canCopyStationTracks(group, offset))
        return false;
    std::vector<RailPlatform> tracks;
    for (int id : station->platforms)
        if (const auto *track = m_stationManager.platform(id))
            tracks.push_back(*track);
    std::map<int, int> nodes, children;
    std::vector<int> source;
    for (const auto &[id, node] : m_scenery->nodes())
    {
        if (node.parent == group)
            source.push_back(id);
        if (node.parent == copy)
            children[source.at(children.size())] = id;
    }
    auto &target = m_stationManager.addGroup(copy, m_scenery->find(copy)->name);
    for (const auto &track : tracks)
    {
        auto &clone = m_stationManager.addTrack(target);
        clone.name = track.name;
        clone.manual = track.manual;
        clone.stopRatio = track.stopRatio;
        clone.edgeMember = children[track.edgeMember];
        clone.edgeIndex = track.edgeIndex;
        for (const auto &span : track.spans)
        {
            const auto *seg = m_network.segment(span.segmentId);
            const float a = std::min(span.begin, span.end), b = std::max(span.begin, span.end);
            auto nodeAt = [&](float d)
            {
                const int original = endNode(m_network, span, d);
                if (original != InvalidRailNodeId && nodes.count(original))
                    return nodes.at(original);
                const int node = m_network.createNode(seg->positionByDistance(d) + offset);
                if (original != InvalidRailNodeId)
                    nodes[original] = node;
                return node;
            };
            const int start = nodeAt(a), end = nodeAt(b);
            const int id = m_network.createSegmentWithTangents(start, end, seg->spline.intervalTangent(a, b, false),
                                                               seg->spline.intervalTangent(a, b, true));
            clone.spans.push_back({id, 0, m_network.segment(id)->cachedLength});
        }
    }
    syncStations(true);
    return true;
}

std::string RailSystem::trackImpact(int id) const
{
    std::string info;
    for (const auto &platform : m_stationManager.platforms())
        if (const auto *station = m_stationManager.station(platform.stationId))
            if (isAnchorOnSegment(platform.anchorId, id) ||
                std::any_of(platform.spans.begin(), platform.spans.end(),
                            [id](auto span) { return span.segmentId == id; }))
                info += " · " + station->name + " " + platform.name;
    for (const auto &point : m_routePointManager.routePoints())
        if (isAnchorOnSegment(point.anchorId, id))
            info += " · " + point.name;
    for (const auto &line : m_lineManager.lines())
        if (std::any_of(line.pathSteps.begin(), line.pathSteps.end(),
                        [id](const auto &step) { return step.segmentId == id; }))
        {
            info += " · " + line.name;
            for (const auto &train : m_trainManager.trains())
                if (train.lineId == line.id)
                    info += u8" 列车#" + std::to_string(train.id);
        }
    return info;
}
}
