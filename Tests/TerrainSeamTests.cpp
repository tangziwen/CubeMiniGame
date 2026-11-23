#include "3D/Terrain/TerrainMeshCache.h"
#include "3D/Terrain/TerrainEditSystem.h"
#include "3D/Terrain/TerrainMesher.h"
#include "3D/Terrain/TerrainNeighborResolver.h"
#include "3D/Terrain/TerrainSampler.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

namespace
{
using namespace tzw;
int failures = 0;

void expect(bool condition, const char* message)
{
    if (!condition)
    {
        ++failures;
        std::cerr << message << '\n';
    }
}

struct MapFixture
{
    std::filesystem::path directory;
    GameMap* map = nullptr;

    MapFixture()
    {
        GAME_MAP_WIDTH_VOXELS = GAME_MAP_HEIGHT_VOXELS = GAME_MAP_DEPTH_VOXELS = 64;
        map = GameMap::shared();
        directory = std::filesystem::temp_directory_path() / ("CubeTerrainSeamTests-"
            + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directory(directory);
    }

    ~MapFixture()
    {
        std::filesystem::remove(directory / "terrain.json");
        std::filesystem::remove(directory / "pages.bin");
        std::filesystem::remove(directory);
    }

    template<typename Density>
    void fill(Density density)
    {
        // Load a CPU-only snapshot: GameMap::init also initializes GPU vegetation.
        std::ofstream manifest(directory / "terrain.json");
        manifest << R"({"Version":2,"WidthVoxels":64,"HeightVoxels":64,"DepthVoxels":64,
            "BlockSize":1,"PageSize":64,"PageCount":1,"PageOrder":"LinearPageIdAscending"})";
        manifest.close();
        std::ofstream pages(directory / "pages.bin", std::ios::binary);
        auto writeUint = [&](uint32_t value)
        {
            pages.write(reinterpret_cast<const char*>(&value), sizeof(value));
        };
        pages.write("TZWTERR1", 8);
        writeUint(2);
        writeUint(64);
        writeUint(1);
        writeUint(0);
        writeUint(0);
        writeUint(0);
        const uint32_t count = 64 * 64 * 64;
        std::vector<unsigned char> bytes(count);
        for (int x = 0; x < 64; ++x)
        {
            for (int y = 0; y < 64; ++y)
            {
                for (int z = 0; z < 64; ++z)
                {
                    bytes[x * 64 * 64 + y * 64 + z] = density(x, y, z);
                }
            }
        }
        writeUint(count);
        pages.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        std::fill(bytes.begin(), bytes.end(), 1);
        writeUint(count);
        pages.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        bytes.assign(count * 4, 0);
        writeUint(count * 4);
        pages.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        pages.close();
        expect(map->unserializeTerrainSnapshot((directory / "terrain.json").string(),
            (directory / "pages.bin").string()), "Load synthetic terrain snapshot");
    }
};

void testSurfaceBrushes(MapFixture& fixture)
{
    fixture.fill([](int, int y, int) { return y <= 20 ? 0 : 255; });
    GameMap* map = fixture.map;
    TerrainEditSystem edits;
    edits.bind(map, nullptr, nullptr);
    const vec3 offset = map->getMapOffset();
    TerrainSurfaceBrush brush;
    brush.centerWorld = offset + vec3(32.f, 20.5f, 32.f);
    brush.radius = 3.f;
    brush.strength = 1.f;
    auto height = [&](int x)
    {
        float h = 0.f;
        expect(edits.surfaceHeightNear(offset + vec3(x, 20.5f, 32), 12.f, h), "Find the edited surface");
        return h - offset.y;
    };

    brush.tool = TerrainSurfaceTool::Paint;
    brush.materialIndex = TerrainMaterialCount;
    expect(!edits.applySurfaceBrush(brush).changed, "Reject an out-of-atlas material");
    brush.materialIndex = 8;
    expect(edits.applySurfaceBrush(brush).changed, "Paint the surface");
    expect(!edits.applySurfaceBrush(brush).changed, "Repeated paint leaves the revision unchanged");
    expect(map->paintedMaterial(32, 12, 32) == -1, "Surface paint leaves the deep volume alone");
    brush.tool = TerrainSurfaceTool::Raise;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 21.5f) < 0.02f, "Raise the center by a voxel");
    expect(std::abs(height(36) - 20.5f) < 0.02f, "Preserve ground outside the footprint");
    brush.tool = TerrainSurfaceTool::Lower;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 20.5f) < 0.02f, "Lower the center again");
    brush.tool = TerrainSurfaceTool::Flatten;
    brush.targetHeight = offset.y + 25.25f;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 25.25f) < 0.02f, "Flatten upward to a sampled fractional height");
    expect(map->paintedMaterial(32, 25, 32) == 8, "Move surface paint onto the raised plateau");
    brush.tool = TerrainSurfaceTool::Smooth;
    brush.centerWorld.y = offset.y + 25.25f;
    edits.applySurfaceBrush(brush);
    expect(height(32) < 25.f && height(32) > 20.5f, "Smooth the local peak toward its neighbors");
    brush.tool = TerrainSurfaceTool::Flatten;
    brush.targetHeight = offset.y + 18.25f;
    edits.applySurfaceBrush(brush);
    expect(std::abs(height(32) - 18.25f) < 0.02f, "Cut back down to the locked plane");
    const auto manifest = (fixture.directory / "terrain.json").string();
    const auto pages = (fixture.directory / "pages.bin").string();
    expect(map->serializeTerrainSnapshot(manifest, pages), "Save the reshaped and painted terrain");
    expect(map->unserializeTerrainSnapshot(manifest, pages), "Reload the new terrain format");
    edits.deformSphere(offset + vec3(32, 18, 32), 1.5f, 0.1f);
    expect(map->sampleVoxel(32, 18, 32).matInfo.matIndex1 == 8, "Keep hand paint after reload and volume edits");
    expect(!edits.deformBox(brush.centerWorld, vec3(1), 0).changed, "A zero-strength stamp leaves the map clean");
}

struct SeamFixture
{
    TerrainOctree octree;
    TerrainMeshCache cache;
    TerrainSampler sampler;
    TerrainNodeKey fineKey;
    TerrainNodeKey coarseKey;

    SeamFixture(GameMap* map, int face)
        : octree(TerrainOctreeConfig::fromVoxelDomain(64, 64, 64, 16, 1, map->getMapOffset()))
        , sampler(TerrainInt3(64, 64, 64))
    {
        int fine[3] = { 2, 2, 2 };
        int coarse[3] = { 1, 1, 1 };
        fine[face / 2] = face % 2 == 0 ? 2 : 1;
        coarse[face / 2] = face % 2 == 0 ? 0 : 1;
        fineKey = TerrainNodeKey(2, fine[0], fine[1], fine[2]);
        coarseKey = TerrainNodeKey(1, coarse[0], coarse[1], coarse[2]);
        resetCut();
    }

    void resetCut()
    {
        octree.renderSet().clear();
        octree.renderSet().addNode(octree.ensureNode(fineKey));
        octree.renderSet().addNode(octree.ensureNode(coarseKey));
    }
};

using PointKey = std::array<int, 3>;
using TriangleKey = std::array<PointKey, 3>;
using EdgeKey = std::array<PointKey, 2>;

int countOpenSeamEdges(SeamFixture& fixture, int axis)
{
    std::set<TriangleKey> triangles;
    TerrainMesher mesher;
    const vec3 offset = fixture.octree.config().mapOffset;
    for (TerrainOctreeNode* node : fixture.octree.renderSet().nodes())
    {
        const auto seams = makeTerrainMeshSeams(fixture.octree, fixture.octree.renderSet(), *node);
        const auto request = makeTerrainMeshRequest(*node, fixture.octree.config(), 1, seams);
        TerrainSampleBuffer buffer;
        expect(fixture.sampler.sample(request, buffer), "Sample seam mesh");
        auto result = mesher.build(request, buffer);
        expect(result.state == TerrainMeshState::Ready, "Build CPU seam mesh");
        Mesh& mesh = *result.mesh;
        for (size_t i = 0; i < mesh.m_indices.size(); i += 3)
        {
            TriangleKey triangle;
            for (int j = 0; j < 3; ++j)
            {
                const vec3 p = mesh.m_vertices[mesh.m_indices[i + j]].m_pos - offset;
                triangle[j] = { static_cast<int>(std::lround(p.x * 10000)),
                    static_cast<int>(std::lround(p.y * 10000)), static_cast<int>(std::lround(p.z * 10000)) };
            }
            std::sort(triangle.begin(), triangle.end());
            triangles.insert(triangle);
        }
    }
    std::map<EdgeKey, int> edges;
    for (const auto& triangle : triangles)
    {
        for (int i = 0; i < 3; ++i)
        {
            EdgeKey edge = { triangle[i], triangle[(i + 1) % 3] };
            std::sort(edge.begin(), edge.end());
            ++edges[edge];
        }
    }
    int openCount = 0;
    for (const auto& pair : edges)
    {
        if (pair.second != 1)
        {
            continue;
        }
        bool nearSeam = true;
        for (const auto& point : pair.first)
        {
            nearSeam &= std::abs(point[axis] - 320000) < 18000;
            nearSeam &= std::abs(point[(axis + 1) % 3] - 400000) < 40000;
            nearSeam &= std::abs(point[(axis + 2) % 3] - 400000) < 40000;
        }
        openCount += nearSeam ? 1 : 0;
    }
    return openCount;
}

void testCurvedSeams(MapFixture& mapFixture)
{
    for (int face = 0; face < 6; ++face)
    {
        const int axis = face / 2;
        const int tangent = (axis + 1) % 3;
        const float center = 31.0f;
        mapFixture.fill([&](int x, int y, int z)
        {
            const float p[3] = { static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) };
            const float a = p[axis] - center;
            const float b = p[tangent] - 37.7f;
            return static_cast<unsigned char>(std::clamp(std::lround(127.5f + 64 * (a * a + b * b - 6.25f)), 0l, 255l));
        });
        SeamFixture fixture(mapFixture.map, face);
        const int before = countOpenSeamEdges(fixture, axis);
        TerrainLodContext context;
        const int refined = fixture.octree.lodSelector().updateCompatibleRenderSet(
            fixture.octree, fixture.cache, fixture.sampler, mapFixture.map, context);
        if (refined > 0)
        {
            expect(!fixture.octree.renderSet().contains(fixture.coarseKey), "Refined coarse parent must leave the render cut");
        }
        const int after = countOpenSeamEdges(fixture, axis);
        expect(after == 0, "Refined curved seam must have no open edges");
        fixture.resetCut();
        expect(fixture.octree.lodSelector().updateCompatibleRenderSet(fixture.octree, fixture.cache,
            fixture.sampler, mapFixture.map, context) == refined, "Cached compatibility must survive distance-based reselection");
        std::cout << "Face " << face << ": open seam edges " << before << " -> " << after << '\n';
    }
}

void testCompatiblePlane(MapFixture& mapFixture)
{
    mapFixture.fill([](int x, int y, int z)
    {
        return static_cast<unsigned char>(std::clamp(64 + 64 * (y - 40), 0, 255));
    });
    for (int face = 0; face < 6; ++face)
    {
        SeamFixture fixture(mapFixture.map, face);
        TerrainLodContext context;
        expect(fixture.octree.lodSelector().updateCompatibleRenderSet(fixture.octree, fixture.cache,
            fixture.sampler, mapFixture.map, context) == 0, "Compatible planes must retain their 2:1 LOD cut");
    }
}

void testEditRechecksCompatibility(MapFixture& mapFixture)
{
    mapFixture.fill([](int, int, int) { return static_cast<unsigned char>(255); });
    SeamFixture fixture(mapFixture.map, 0);
    TerrainLodContext context;
    auto update = [&]()
    {
        return fixture.octree.lodSelector().updateCompatibleRenderSet(fixture.octree,
            fixture.cache, fixture.sampler, mapFixture.map, context);
    };
    expect(update() == 0, "Empty seam is compatible before editing");
    TerrainEditBounds edit;
    edit.voxelMin = TerrainInt3(31, 40, 40);
    edit.voxelMaxExclusive = TerrainInt3(32, 41, 41);
    auto write = [&](unsigned char density)
    {
        expect(mapFixture.map->writeVoxelDensity(31, 40, 40, density), "Edit seam fixture density");
        fixture.octree.markDirtyInBounds(edit);
        fixture.cache.invalidateInBounds(edit, fixture.octree.config());
    };
    auto changed = [&] { return fixture.cache.stitchRequirementsChanged(fixture.octree,
        fixture.sampler, mapFixture.map, 0.f); };
    auto cachedPair = [&] {
        return fixture.cache.find(fixture.fineKey)->stitchCompatibility.count(fixture.coarseKey) != 0;
    };
    TerrainEditBounds interior{TerrainInt3(39,39,39), TerrainInt3(40,40,40)};
    fixture.cache.invalidateInBounds(interior, fixture.octree.config());
    expect(cachedPair() && !changed(), "An interior edit preserves the cached boundary check");
    fixture.cache.invalidateInBounds(edit, fixture.octree.config(), false);
    expect(cachedPair() && !changed(), "Painting a seam preserves its cached density classification");
    fixture.cache.invalidateInBounds(edit, fixture.octree.config());
    expect(!changed(), "An unchanged boundary classification keeps the target LOD");
    write(0);
    expect(changed(), "A newly incompatible boundary changes the target");
    expect(update() > 0, "An edit must invalidate the cached compatible classification");
    write(255);
    expect(changed(), "A repaired boundary releases its forced refinement");
    fixture.resetCut();
    expect(update() == 0, "Removing an edit must allow the original coarse LOD again");
}

void testEditFootprint()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(1024, 1024, 1024, 16, 1, vec3(0, 0, 0));
    for (int power = 0; power < 4; ++power)
    {
        TerrainOctree octree(config);
        TerrainMeshCache cache;
        const int stride = 1 << power;
        for (int axis = 0; axis < 3; ++axis)
        {
            for (int side : { -1, 1 })
            {
                int f[3] = {2,2,2}, c[3] = {1,1,1};
                f[axis] = side < 0 ? 2 : 3;
                c[axis] = side < 0 ? 0 : 2;
                const TerrainNodeKey key(config.maxDepth - power, f[0], f[1], f[2]);
                const TerrainNodeKey neighbor(key.level - 1, c[0], c[1], c[2]);
                auto* node = octree.ensureNode(key);
                const int origin = f[axis] * 16 * stride;
                const int end = origin + 16 * stride;
                for (int outside = 0; outside <= 1; ++outside)
                {
                    int p[3] = {36 * stride, 36 * stride, 36 * stride};
                    p[axis] = side < 0 ? origin - 2 * stride - outside : end + 2 * stride + outside;
                    TerrainEditBounds edit;
                    edit.voxelMin = TerrainInt3(p[0], p[1], p[2]);
                    edit.voxelMaxExclusive = edit.voxelMin + TerrainInt3(1, 1, 1);
                    for (auto state : { TerrainMeshState::Ready, TerrainMeshState::Empty })
                    {
                        auto& entry = cache.ensure(key);
                        entry.state = state;
                        entry.stitchCompatibility[neighbor] = {};
                        node->setDirty(false);
                        octree.markDirtyInBounds(edit);
                        cache.invalidateInBounds(edit, config);
                        expect(node->isDirty() == (outside == 0), "Dirty footprint must include coarse endpoints only");
                        expect((entry.stitchCompatibility.count(neighbor) == 0) == (outside == 0), "Edits must invalidate seam checks, even without a cached mesh");
                        if (!outside)
                        {
                            expect(entry.state == TerrainMeshState::Empty, "Coarse-corner edits must invalidate mesh data");
                        }
                    }
                }
            }
        }
    }
}

void testMixedCut(MapFixture& fixture)
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(64, 64, 64, 16, 1, fixture.map->getMapOffset());
    // Axis planes exercise duplicate ownership; oblique planes cross seam edges/corners.
    const std::array<int, 4> planes[] = { {1,0,0,0}, {0,1,0,0}, {0,0,1,0},
        {-2,1,1,0}, {-2,1,1,1}, {-2,1,1,6}, {-1,2,1,3} };
    for (const auto& plane : planes)
    {
        fixture.fill([&](int x, int y, int z)
        {
            return static_cast<unsigned char>(std::clamp(std::lround(127.5 + 16 *
                (plane[0] * (x - 32) + plane[1] * (y - 32) + plane[2] * (z - 32) + plane[3])), 0l, 255l));
        });
        for (int refinedChild = 0; refinedChild < 8; ++refinedChild)
        {
            TerrainOctree octree(config);
            TerrainSampler sampler(TerrainInt3(64, 64, 64));
            TerrainMesher mesher;
            for (int i = 0; i < 8; ++i)
            {
                const TerrainNodeKey key = TerrainNodeKey().child(i);
                if (i == refinedChild)
                {
                    for (int j = 0; j < 8; ++j)
                    {
                        octree.renderSet().addNode(octree.ensureNode(key.child(j)));
                    }
                }
                else
                {
                    octree.renderSet().addNode(octree.ensureNode(key));
                }
            }
            std::map<TriangleKey, int> triangles;
            std::map<EdgeKey, int> edges;
            std::map<EdgeKey, int> orientations;
            int degenerate = 0, wrongWinding = 0;
            auto interior = [](const PointKey& p)
            {
                return p[0] > 20000 && p[0] < 620000 && p[1] > 20000 && p[1] < 620000
                    && p[2] > 20000 && p[2] < 620000;
            };
            for (TerrainOctreeNode* node : octree.renderSet().nodes())
            {
                const auto seams = makeTerrainMeshSeams(octree, octree.renderSet(), *node);
                const auto request = makeTerrainMeshRequest(*node, config, 1, seams);
                TerrainSampleBuffer buffer;
                expect(sampler.sample(request, buffer), "Sample mixed LOD cut");
                auto result = mesher.build(request, buffer);
                expect(result.mesh != nullptr, "Build mixed LOD cut");
                if (!result.mesh)
                {
                    continue;
                }
                const Mesh& mesh = *result.mesh;
                for (size_t i = 0; i < mesh.m_indices.size(); i += 3)
                {
                    TriangleKey triangle;
                    vec3 positions[3];
                    for (int j = 0; j < 3; ++j)
                    {
                        positions[j] = mesh.m_vertices[mesh.m_indices[i+j]].m_pos - config.mapOffset;
                        const vec3& p = positions[j];
                        triangle[j] = {static_cast<int>(std::lround(p.x * 10000)),
                            static_cast<int>(std::lround(p.y * 10000)), static_cast<int>(std::lround(p.z * 10000))};
                    }
                    if (interior(triangle[0]) && interior(triangle[1]) && interior(triangle[2]))
                    {
                        const vec3 normal = vec3::CrossProduct(positions[1] - positions[0], positions[2] - positions[0]);
                        degenerate += normal.squaredLength() <= 1e-18f;
                        if (vec3::DotProduct(normal, vec3(static_cast<float>(plane[0]), static_cast<float>(plane[1]), static_cast<float>(plane[2]))) < 0)
                        {
                            ++wrongWinding;
                            std::cerr << "Flipped triangle";
                            for (const auto& p : positions)
                            {
                                std::cerr << " (" << p.x << ',' << p.y << ',' << p.z << ')';
                            }
                            std::cerr << '\n';
                        }
                    }
                    for (int j = 0; j < 3; ++j)
                    {
                        EdgeKey edge = {triangle[j], triangle[(j+1)%3]};
                        const int orientation = edge[0] < edge[1] ? 1 : -1;
                        std::sort(edge.begin(), edge.end());
                        ++edges[edge];
                        orientations[edge] += orientation;
                    }
                    std::sort(triangle.begin(), triangle.end());
                    ++triangles[triangle];
                }
            }
            int duplicates = 0, open = 0, nonmanifold = 0, inconsistent = 0;
            for (const auto& pair : triangles)
            {
                duplicates += pair.second > 1;
            }
            for (const auto& pair : edges)
            {
                if (!interior(pair.first[0]) || !interior(pair.first[1]))
                {
                    continue;
                }
                open += pair.second == 1;
                nonmanifold += pair.second > 2;
                inconsistent += pair.second == 2 && orientations[pair.first] != 0;
            }
            if (duplicates || open || nonmanifold || degenerate || wrongWinding || inconsistent)
            {
                std::cerr << "Mixed cut " << refinedChild << " plane " << plane[0] << ',' << plane[1]
                    << ',' << plane[2] << ',' << plane[3] << ": duplicate=" << duplicates << " open=" << open
                    << " nonmanifold=" << nonmanifold << " degenerate=" << degenerate
                    << " winding=" << wrongWinding << " orientation=" << inconsistent << '\n';
            }
            expect(duplicates == 0 && open == 0 && nonmanifold == 0 && degenerate == 0
                && wrongWinding == 0 && inconsistent == 0, "Mixed cut must have unique, consistently oriented manifold faces");
        }
    }
}

void testClosedCurvedCut(MapFixture& fixture)
{
    fixture.fill([](int x, int y, int z)
    {
        const double dx = x - 31.3, dy = y - 30.7, dz = z - 31.8;
        return static_cast<unsigned char>(std::clamp(std::lround(127.5 + 32 *
            (std::sqrt(dx*dx + dy*dy + dz*dz) - 10.0)), 0l, 255l));
    });
    for (int refined = 0; refined < 8; ++refined)
    {
        const auto config = TerrainOctreeConfig::fromVoxelDomain(64,64,64,16,1,fixture.map->getMapOffset());
        TerrainOctree octree(config);
        TerrainMeshCache cache;
        TerrainSampler sampler(TerrainInt3(64,64,64));
        TerrainMesher mesher;
        for (int i = 0; i < 8; ++i)
        {
            const auto key = TerrainNodeKey().child(i);
            if (i == refined)
            {
                for (int j = 0; j < 8; ++j)
                {
                    octree.renderSet().addNode(octree.ensureNode(key.child(j)));
                }
            }
            else
            {
                octree.renderSet().addNode(octree.ensureNode(key));
            }
        }
        TerrainLodContext context;
        octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context);
        std::map<EdgeKey,int> edges;
        std::set<TriangleKey> triangles;
        for (auto* node : octree.renderSet().nodes())
        {
            const auto request = makeTerrainMeshRequest(*node,config,1,
                makeTerrainMeshSeams(octree,octree.renderSet(),*node));
            TerrainSampleBuffer buffer;
            expect(sampler.sample(request,buffer), "Sample curved cut");
            auto result = mesher.build(request,buffer);
            const Mesh& mesh = *result.mesh;
            for (size_t i=0;i<mesh.m_indices.size();i+=3)
            {
                TriangleKey triangle;
                for (int j=0;j<3;++j)
                {
                    const vec3 p=mesh.m_vertices[mesh.m_indices[i+j]].m_pos-config.mapOffset;
                    triangle[j]={static_cast<int>(std::lround(p.x*10000)),
                        static_cast<int>(std::lround(p.y*10000)),static_cast<int>(std::lround(p.z*10000))};
                }
                for (int j=0;j<3;++j)
                {
                    EdgeKey edge={triangle[j],triangle[(j+1)%3]};
                    std::sort(edge.begin(),edge.end());
                    ++edges[edge];
                }
                std::sort(triangle.begin(),triangle.end());
                expect(triangles.insert(triangle).second,"Curved cut must not emit duplicate triangles");
            }
        }
        expect(!triangles.empty(),"Curved cut must contain a surface");
        int invalid=0;
        for (const auto& pair : edges)
        {
            invalid += pair.second != 2;
        }
        if (invalid)
        {
            std::cerr << "Curved cut " << refined << " invalid edges: " << invalid << '\n';
        }
        expect(invalid==0,"Entire closed curved cut must be watertight and manifold");
    }
}

void testDiagonalCompatibility(MapFixture& fixture)
{
    fixture.fill([](int,int,int){return static_cast<unsigned char>(255);});
    const auto config=TerrainOctreeConfig::fromVoxelDomain(64,64,64,16,1,fixture.map->getMapOffset());
    for (int contactAxes : {2,3})
    {
        TerrainOctree octree(config);
        TerrainMeshCache cache;
        TerrainSampler sampler(TerrainInt3(64,64,64));
        const TerrainNodeKey fineKey(2,2,2,2);
        const TerrainNodeKey coarseKey(1,0,0,contactAxes==3?0:1);
        auto reset=[&]()
        {
            octree.renderSet().clear();
            octree.renderSet().addNode(octree.ensureNode(fineKey));
            octree.renderSet().addNode(octree.ensureNode(coarseKey));
        };
        reset();
        TerrainLodContext context;
        expect(octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context)==0,
            "Empty diagonal contact is compatible");
        const TerrainInt3 point(31,31,contactAxes==3?31:40);
        expect(fixture.map->writeVoxelDensity(point.x,point.y,point.z,0),"Write diagonal fine-only feature");
        TerrainEditBounds edit;
        edit.voxelMin=point;
        edit.voxelMaxExclusive=point+TerrainInt3(1,1,1);
        cache.invalidateInBounds(edit,config);
        expect(octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context)>0,
            "A missing coarse dual vertex at an edge/corner must refine its owner");
        expect(!octree.renderSet().contains(coarseKey),"Unsafe diagonal coarse neighbor must leave the cut");
        fixture.map->writeVoxelDensity(point.x,point.y,point.z,255);
        cache.invalidateInBounds(edit,config);
        reset();
        expect(octree.lodSelector().updateCompatibleRenderSet(octree,cache,sampler,fixture.map,context)==0,
            "Removing the diagonal edit must permit coarse LOD again");
    }
}

void testDiagonalBalance()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(128,128,128,16,1,vec3(0,0,0));
    TerrainOctree octree(config);
    const TerrainNodeKey coarse(1,0,0,0), fine(2,2,2,2);
    octree.renderSet().addNode(octree.ensureNode(coarse));
    octree.renderSet().addNode(octree.ensureNode(fine));
    TerrainLodContext context;
    expect(octree.refineRenderNode(fine,context),"Refine diagonal fine node");
    expect(!octree.renderSet().contains(coarse),"2:1 balancing must include corner contacts");
    for (auto* node : octree.renderSet().nodes())
    {
        const auto seams = makeTerrainMeshSeams(octree,octree.renderSet(),*node);
        for (const auto& neighbor : seams.neighbors)
        {
            expect(std::abs(node->key().level-neighbor.key.level)<=1,"Every touching leaf pair must obey 2:1 balance");
        }
    }
}

void testDiagonalSeamIdentity()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(128,128,128,16,1,vec3(0,0,0));
    TerrainOctree octree(config);
    TerrainMeshCache cache;
    auto* node = octree.ensureNode(TerrainNodeKey(2,1,1,1));
    auto* diagonal = octree.ensureNode(TerrainNodeKey(2,2,2,2));
    octree.renderSet().addNode(node);
    octree.renderSet().addNode(diagonal);
    const auto before = makeTerrainMeshSeams(octree,octree.renderSet(),*node);
    auto request = cache.makeRequest(*node,config,before);
    cache.markRequested(request);
    cache.storeReady(request,std::make_unique<Mesh>());
    TerrainLodContext context;
    expect(octree.refineRenderNode(diagonal->key(),context),"Refine a corner-only neighbor");
    const auto after = makeTerrainMeshSeams(octree,octree.renderSet(),*node);
    expect(before.faces == after.faces,"A diagonal LOD change leaves the six face modes unchanged");
    expect(before != after,"Seam identity must include diagonal LOD changes");
    expect(!cache.hasFreshReadyMesh(node->key(),after),"A diagonal LOD change must rebuild the old mesh");
}

void testAtomicMeshCommit()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(64, 64, 64, 16, 1, vec3(0,0,0));
    TerrainOctree octree(config);
    TerrainMeshCache cache;
    TerrainRenderSet target;
    auto* parent = octree.ensureNode(TerrainNodeKey(1,0,0,0));
    auto parentRequest = cache.makeRequest(*parent, config);
    cache.markRequested(parentRequest);
    cache.storeReady(parentRequest, std::make_unique<Mesh>());
    Mesh* parentMesh = cache.find(parent->key())->mesh.get();
    for (int i = 0; i < 8; ++i)
    {
        target.addNode(octree.ensureNode(parent->key().child(i)));
    }
    for (int i = 0; i < 8; ++i)
    {
        auto request = cache.makeRequest(*target.nodes()[i], config);
        cache.markRequested(request);
        expect(cache.storePending(request, std::make_unique<Mesh>()), "Stage child mesh");
        if (i < 7)
        {
            expect(!cache.commitReadyMeshes(target), "Incomplete child cut must not publish any meshes");
            expect(cache.find(target.nodes()[0]->key())->mesh == nullptr, "First ready child must remain pending");
            expect(cache.find(parent->key())->mesh.get() == parentMesh, "Parent mesh must remain alive");
        }
    }
    expect(cache.commitReadyMeshes(target), "Complete child cut must publish together, including empty meshes");
    Mesh* previous = cache.find(target.nodes()[0]->key())->mesh.get();
    auto replacement = cache.makeRequest(*target.nodes()[0], config);
    cache.markRequested(replacement);
    cache.storePending(replacement, std::make_unique<Mesh>());
    cache.invalidate(target.nodes()[1]->key());
    expect(!cache.commitReadyMeshes(target), "Dirty seam neighbor must block a replacement cut");
    expect(cache.find(target.nodes()[0]->key())->mesh.get() == previous, "Pending seam rebuild must retain the displayed mesh");
    previous->addVertex(VertexData(vec3(17,23,29)));
    const auto neighborRequest = cache.makeRequest(*target.nodes()[1],config);
    cache.markRequested(neighborRequest);
    cache.storePending(neighborRequest,std::make_unique<Mesh>());
    expect(cache.commitReadyMeshes(target),"Finished seam replacements must commit together");
    expect(previous->m_vertices.size()==1 && previous->m_vertices[0].m_pos.x==17,
        "Replaced meshes must stay alive until old drawables are detached");
    cache.releaseRetiredMeshes();

    cache.invalidate(target.nodes()[0]->key());
    expect(!cache.storePending(replacement, std::make_unique<Mesh>()), "Reject a stale result after editing");
    expect(cache.find(target.nodes()[0]->key())->pendingMesh == nullptr, "Editing must discard pending results");
}

void testLocalHandoffs()
{
    const auto config = TerrainOctreeConfig::fromVoxelDomain(128,128,128,16,1,vec3());
    TerrainOctree octree(config);
    TerrainMeshCache cache;
    TerrainRenderSet active, target;
    auto build = [&](TerrainOctreeNode* node, const TerrainMeshSeamSet& seams = {})
    {
        auto request = cache.makeRequest(*node, config, seams);
        cache.markRequested(request);
        cache.storePending(request, std::make_unique<Mesh>());
        node->setDirty(false);
    };
    auto publish = [&] {
        cache.publishReadyMeshes(target, std::vector<TerrainMeshSeamSet>(target.size()), active);
    };
    auto* a = octree.ensureNode(TerrainNodeKey(1,0,0,0));
    auto* b = octree.ensureNode(TerrainNodeKey(1,1,0,0));
    auto* far = octree.ensureNode(TerrainNodeKey(1,1,1,1));
    target.addNode(a);
    target.addNode(b);
    target.addNode(far);
    build(a);
    publish();
    expect(active.size() == 1 && active.contains(a->key()), "Cold start shows a ready leaf immediately");
    build(b);
    publish();

    target.clear();
    std::vector<TerrainOctreeNode*> leaves;
    for (int i = 0; i < 8; ++i)
    {
        auto key = a->key().child(i);
        if (i == 7)
        {
            for (int j = 0; j < 8; ++j) leaves.push_back(octree.ensureNode(key.child(j)));
        }
        else leaves.push_back(octree.ensureNode(key));
        target.addNode(octree.ensureNode(b->key().child(i)));
    }
    for (auto* leaf : leaves) target.addNode(leaf);
    target.addNode(far);
    for (size_t i = 0; i + 1 < leaves.size(); ++i) build(leaves[i]);
    TerrainMeshSeamSet staleSeams;
    staleSeams.faces[0].mode = TerrainMeshSeamMode::Boundary;
    build(leaves.back(), staleSeams);
    build(far);
    publish();
    expect(active.size() == 3 && active.contains(a->key()) && active.contains(b->key())
        && active.contains(far->key()), "Hold a parent while its mixed-depth replacements load; publish unrelated space");
    build(leaves.back());
    publish();
    expect(!active.contains(a->key()) && active.contains(b->key()) && active.size() == leaves.size()+2,
        "One branch refines without waiting for another, including known empty leaves");

    target.clear();
    target.addNode(a);
    cache.invalidate(a->key());
    publish();
    expect(active.size() == leaves.size(), "Keep all descendants while coarsening; evict out-of-view branches");
    // The camera reverses while the coarse replacement is still unavailable.
    target.clear();
    for (auto* leaf : leaves) target.addNode(leaf);
    build(a);
    publish();
    expect(active.size() == leaves.size() && !active.contains(a->key()), "Ignore an obsolete parent after retargeting");
    target.clear();
    target.addNode(a);
    publish();
    expect(active.size() == 1 && active.contains(a->key()), "A ready parent replaces all displayed descendants");
    Mesh* displayed = cache.find(a->key())->mesh.get();
    cache.invalidate(a->key());
    publish();
    expect(active.contains(a->key()) && cache.find(a->key())->mesh.get() == displayed, "Keep displayed dirty geometry");
    build(a);
    publish();
    expect(cache.find(a->key())->mesh.get() != displayed && active.size() == 1, "Refresh an edited leaf in place");
}

}

int main()
{
    tzw::EngineDef::isUseVulkan = true;
    MapFixture mapFixture;
    testCurvedSeams(mapFixture);
    testCompatiblePlane(mapFixture);
    testEditRechecksCompatibility(mapFixture);
    testEditFootprint();
    testSurfaceBrushes(mapFixture);
    testMixedCut(mapFixture);
    testClosedCurvedCut(mapFixture);
    testDiagonalCompatibility(mapFixture);
    testDiagonalBalance();
    testDiagonalSeamIdentity();
    testAtomicMeshCommit();
    testLocalHandoffs();
    return failures == 0 ? 0 : 1;
}
