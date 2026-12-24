#include "GameWorld.h"
#include "GameState.h"
#include "Game/EditorCamera.h"
#include "Rendering/GraphicsRenderer.h"
#include "EngineSrc/3D/Terrain/GameMap.h"
#include "EngineSrc/3D/Terrain/GameMapConfig.h"
#include "EngineSrc/Event/EventMgr.h"
#include "Utility/log/Log.h"
#include "Utility/misc/Tmisc.h"
#include <algorithm>
#include "CropSystem.h"
#include "Collision/PhysicsMgr.h"
#include "BuildingSystem.h"
#include "ScriptPy/ScriptPyMgr.h"
#include "AssistDrawSystem.h"
#include "GameItemMgr.h"
#include "PartSurfaceMgr.h"
#include "BulletMgr.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/filewritestream.h"
#include "rapidjson/prettywriter.h"
#include "Utility/file/Tfile.h"
#include "Engine/Engine.h"
#include "Engine/WorkerThreadSystem.h"
#include "Shader/ShaderMgr.h"
#include <filesystem>
#include "LoadingUI.h"
#include "EngineSrc/3D/Terrain/TerrainRuntime.h"
#include "EngineSrc/3D/Terrain/TerrainOctreeTypes.h"
#include "EngineSrc/3D/Terrain/TerrainEditSystem.h"
#include "Rail/RailSystem.h"
#include "LayoutVegetation.h"
#include "LayoutWater.h"
#include "2D/NotificationSystem.h"
#include "ScenerySystem.h"
#include "SceneryVisuals.h"

#include "Utility/file/JsonUtility.h"

#include <cstdio>
#include <system_error>

namespace tzw {

namespace
{
void initTerrainMap(const WorldInfo& world, int width, int depth, int height, float ratio)
{
	GameMapInitInfo info;
	info.ratio = ratio;
	info.widthVoxels = width;
	info.depthVoxels = depth;
	info.heightVoxels = height;
	info.blockSize = BLOCK_SIZE;
	info.proceduralSeed = world.m_proceduralSeed;
	GameMap* map = GameMap::shared();
	// The world option IDs and the snapshot's MapType enum have opposite ordering.
	map->setMapType(world.m_terrainProceduralType == 0 ? GameMap::MapType::Plain : GameMap::MapType::Noise);
	map->setMaxHeight(10);
	map->setMinHeight(3);
	map->init(info);
}

bool writeJsonFile(const std::filesystem::path& filePath, const rapidjson::Value& value)
{
	const std::string pathString = filePath.string();
	FILE* file = fopen(pathString.c_str(), "w");
	if (!file)
	{
		tlog("[error] failed to write json file %s", pathString.c_str());
		return false;
	}

	char writeBuffer[65536];
	rapidjson::FileWriteStream stream(file, writeBuffer, sizeof(writeBuffer));
	rapidjson::PrettyWriter<rapidjson::FileWriteStream> writer(stream);
	writer.SetIndent('\t', 1);
	const bool writeOk = value.Accept(writer) && ferror(file) == 0;
	const bool closeOk = fclose(file) == 0;
	if (!writeOk || !closeOk)
	{
		tlog("[error] failed to finish json file %s", pathString.c_str());
		return false;
	}
	return true;
}
}

bool WorldInfo::save(std::string filepath)
{
	rapidjson::Document doc;
	doc.SetObject();
	auto& aloc = doc.GetAllocator();
	doc.AddMember("WorldName", std::string(m_gameName), aloc);
	doc.AddMember("GameMode", m_gameMode, aloc);
	doc.AddMember("TerrainProceduralType", m_terrainProceduralType, aloc);
	doc.AddMember("ProceduralSeed", m_proceduralSeed, aloc);
	return writeJsonFile(filepath, doc);
}

void WorldInfo::load(std::string filepath)
{
	rapidjson::Document doc = Tfile::shared()->getJsonObject(filepath);
	std::string worldName = doc["WorldName"].GetString();
	if (WorldStorage::validName(worldName))
		strcpy(m_gameName, worldName.c_str());
	m_gameMode = doc["GameMode"].GetInt();
	m_terrainProceduralType = doc.HasMember("TerrainProceduralType") ? doc["TerrainProceduralType"].GetInt() : 1;
	m_proceduralSeed = doc.HasMember("ProceduralSeed") ? doc["ProceduralSeed"].GetInt() : 1337;
	tlog("world %s load finished, GameMode %d TerrainProceduralType %d ProceduralSeed %d", m_gameName, m_gameMode, m_terrainProceduralType, m_proceduralSeed);
}

GameWorld *GameWorld::m_instance = nullptr;
GameWorld *GameWorld::shared()
{
    if(!m_instance)
    {
        m_instance = new GameWorld();
    }
    return m_instance;
}

void GameWorld::initScenery()
{
	const char* path = "Blocks/Scenery.json";
	rapidjson::Document data;
	if (Tfile::shared()->isExist(path))
		data.Parse(Tfile::shared()->getData(path, true).getString().c_str());
	m_scenery = std::make_unique<ScenerySystem>();
	if (!m_scenery->loadCatalog(data))
	{
		tlog("[error] invalid or missing scenery catalog %s", path);
		m_scenery.reset();
		return;
	}
	m_sceneryVisuals = std::make_unique<SceneryVisuals>(m_mainRoot);
}

void GameWorld::createWorld(Scene *scene, int widthVoxels, int depthVoxels, int heightVoxels, float ratio)
{
    m_scene = scene;
    m_width = widthVoxels;
    m_depth = depthVoxels;
    m_height = heightVoxels;
	initTerrainMap(m_currWorldInfo, widthVoxels, depthVoxels, heightVoxels, ratio);
	CropSystem::shared()->initFromFile();

	vec3 mapOffset = GameMap::shared()->getMapOffset();
	TerrainOctreeConfig config = TerrainOctreeConfig::fromVoxelDomain(
		GameMap::shared()->widthVoxels(), GameMap::shared()->heightVoxels(), GameMap::shared()->depthVoxels(),
		TERRAIN_MESH_CELL_COUNT, GameMap::shared()->blockSize(), mapOffset);
	m_terrainRuntime = std::make_unique<TerrainRuntime>();
	m_terrainRuntime->init(config);
	m_terrainRuntime->setDebugWireframeEnabled(false);
	m_water = std::make_unique<LayoutWater>(m_mainRoot);
	m_vegetation = std::make_unique<LayoutVegetation>();
	m_vegetation->initVisuals();
	initScenery();
	m_railSystem = std::make_unique<RailSystem>();
	m_railSystem->init();
	m_railSystem->bindScenery(m_scenery.get());
}

void GameWorld::createWorldFromFile(Scene* scene, int widthVoxels, int depthVoxels, int heightVoxels, float ratio, std::string filePath)
{
	(void)filePath;
	m_scene = scene;
	m_width = widthVoxels;
    m_depth = depthVoxels;
    m_height = heightVoxels;
	initTerrainMap(m_currWorldInfo, widthVoxels, depthVoxels, heightVoxels, ratio);
	CropSystem::shared()->initFromFile();
	const auto& worldLocation = m_loadLocation;
	const std::filesystem::path terrainManifestPath = worldLocation / "Terrain.json";
	const std::filesystem::path terrainPagePath = worldLocation / "TerrainPages.bin";
	if (std::filesystem::exists(terrainManifestPath)
		&& !GameMap::shared()->unserializeTerrainSnapshot(terrainManifestPath.string(), terrainPagePath.string()))
	{
		m_loadFailed = true;
		tlog("[error] failed to load terrain snapshot %s", terrainManifestPath.string().c_str());
	}

	vec3 mapOffset = GameMap::shared()->getMapOffset();
	TerrainOctreeConfig config = TerrainOctreeConfig::fromVoxelDomain(
		GameMap::shared()->widthVoxels(), GameMap::shared()->heightVoxels(), GameMap::shared()->depthVoxels(),
		TERRAIN_MESH_CELL_COUNT, GameMap::shared()->blockSize(), mapOffset);
	m_terrainRuntime = std::make_unique<TerrainRuntime>();
	m_terrainRuntime->init(config);
	m_water = std::make_unique<LayoutWater>(m_mainRoot);
	m_vegetation = std::make_unique<LayoutVegetation>();
	m_vegetation->initVisuals();
	initScenery();
	m_railSystem = std::make_unique<RailSystem>();
	m_railSystem->init();
	m_railSystem->bindScenery(m_scenery.get());
	const std::filesystem::path railPath = worldLocation / "Rail.json";
	if (std::filesystem::exists(railPath))
	{
		rapidjson::Document railDoc = Tfile::shared()->getJsonObject(railPath.u8string());
		if (!m_railSystem->unserialize(railDoc))
		{
			m_loadFailed = true;
			tlog("[error] failed to load rail data %s", railPath.string().c_str());
			m_railSystem->clear();
			m_railSystem->init();
		}
	}
}

vec3 GameWorld::worldToGrid(vec3 world)
{
    return vec3((world.x+1) / BLOCK_SIZE, (world.y+1) / BLOCK_SIZE, (-world.z+1) / BLOCK_SIZE);
}

vec3 GameWorld::gridToChunk(vec3 grid)
{
    return vec3(grid.x / MAX_BLOCK, grid.y / MAX_BLOCK, grid.z / MAX_BLOCK);
}

CubePlayer *GameWorld::getPlayer() const
{
    return m_player;
}

void GameWorld::setPlayer(CubePlayer *player)
{
    m_player = player;
}

void GameWorld::onFrameUpdate(float delta)
{
	if (m_currentState != GAME_STATE_RUNNING)
		return;

	if (m_terrainRuntime && m_terrainRuntime->isActive())
	{
		Camera* viewCamera = m_scene->defaultCamera();
		const vec3 viewerPosition = viewCamera ? viewCamera->getTransform().getTranslation() : m_player->getPos();
		EditorCamera* editor = m_player ? m_player->editorCamera() : nullptr;
		const vec3* focus = editor && viewCamera == editor && editor->mode() == EditorCamera::Mode::CityBuilder
			? &editor->focusPosition() : nullptr;
		auto& gi = GraphicsRenderer::shared()->renderSettings().sdfgi();
		gi.hasFocus = focus != nullptr;
		if (focus) gi.focus = *focus;
		m_terrainRuntime->update(viewerPosition, m_mainRoot, delta, focus);
	}
	if (m_railSystem)
	{
		m_railSystem->update(m_mainRoot, delta, GameState::shared()->getPlayerMode() == PlayerMode::Builder);
	}

	m_saveElapsed += delta;
	if (m_saveElapsed >= 120.f)
	{
		m_saveElapsed = 0;
		autosave();
	}
	BuildingSystem::shared()->update(delta);
	AssistDrawSystem::shared()->handleDraw(delta);
	BulletMgr::shared()->handleDraw(delta);
}

void GameWorld::startGame(WorldInfo worldInfo)
{
	m_currWorldInfo = worldInfo;
	prepare();
	WorkerThreadSystem::shared()->pushMainThreadOrderWithLoading("Init Map",
		WorkerJob([&]()
	{
		auto player = new CubePlayer(m_mainRoot);
		GameWorld::shared()->setPlayer(player);
		Tmisc::DurationBegin();
		createWorld(g_GetCurrScene(), GAME_MAP_WIDTH_VOXELS, GAME_MAP_DEPTH_VOXELS, GAME_MAP_HEIGHT_VOXELS, 0.05);
		tlog("init chunk cost : %d", Tmisc::DurationEnd());
		vec2 startPos = GameMap::shared()->getCenterOfMap();
		float height = GameMap::shared()->getHeight(startPos);
		m_player->setPos(vec3(startPos.x, height + 0.5, startPos.y));
		m_player->enterBuilderView();
	}));
	WorkerThreadSystem::shared()->pushMainThreadOrder(WorkerJob([&]()
	{
		//call Script
		ScriptPyMgr::shared()->callFunPyVoid("tzw", "on_game_start");
		
		setCurrentState(GAME_STATE_RUNNING);
	}));
	
}

void GameWorld::loadGame(std::string worldName, bool automatic)
{
	const auto folder = Engine::shared()->getSavedDataDir() / (automatic ? "AutoSave" : "Save") /
		std::filesystem::u8path(worldName);
	m_loadLocation = automatic ? WorldStorage::latest(folder) : folder;
	if (m_loadLocation.empty())
		return;
	m_currWorldInfo.load((m_loadLocation / "meta.json").u8string());
	prepare();
	WorkerThreadSystem::shared()->pushMainThreadOrderWithLoading("Init Map",
		WorkerJob([&]()
	{
		auto player = new CubePlayer(m_mainRoot);
		GameWorld::shared()->setPlayer(player);
		createWorldFromFile(g_GetCurrScene(), GAME_MAP_WIDTH_VOXELS, GAME_MAP_DEPTH_VOXELS, GAME_MAP_HEIGHT_VOXELS, 0.05, "");
		loadPlayerInfo();
	}));

	WorkerThreadSystem::shared()->pushMainThreadOrder(WorkerJob([=]()
	{
		std::filesystem::path staticObjPath =  m_loadLocation / "StaticObj.json";
		rapidjson::Document doc = Tfile::shared()->getJsonObject(staticObjPath.u8string());
		//load Static IslandList
		BuildingSystem::shared()->loadStatic(doc);
		if (m_scenery && doc.HasMember("Scenery") && !m_scenery->unserialize(doc["Scenery"]))
		{
			tlog("[error] invalid scenery in %s", staticObjPath.string().c_str());
			m_railSystem->bindScenery(nullptr);
			m_scenery.reset();
			m_sceneryVisuals.reset();
		}
		if (doc.HasMember("Water") && !m_water->unserialize(doc["Water"]))
			m_loadFailed = true;
		if (doc.HasMember("Vegetation") && !m_vegetation->unserialize(doc["Vegetation"]))
		{
			m_loadFailed = true;
			tlog("[error] invalid vegetation in %s", staticObjPath.string().c_str());
		}
	}));
	WorkerThreadSystem::shared()->pushMainThreadOrder(WorkerJob([&]()
	{
		//call Script
		//ScriptPyMgr::shared()->callFunPyVoid("on_game_start");
		setCurrentState(GAME_STATE_RUNNING);
	}));
}

bool GameWorld::saveGame()
{
    if (m_loadFailed || !m_scenery)
    {
        NotificationSystem::shared()->push(u8"世界加载不完整，已阻止覆盖存档", NotificationLevel::Error);
        return false;
    }
    if (!WorldStorage::validName(m_currWorldInfo.m_gameName) || !saveSnapshot(getWorldLocation()))
    {
        NotificationSystem::shared()->push(u8"保存世界失败", NotificationLevel::Error);
        return false;
    }
    NotificationSystem::shared()->push(std::string(u8"已保存世界 · ") + m_currWorldInfo.m_gameName);
    return true;
}

std::string GameWorld::snapshotKey()
{
	// Check railway data only at save intervals. Camera movement and editor previews are transient.
	rapidjson::Document railway;
	if (m_railSystem)
		m_railSystem->serialize(railway, railway.GetAllocator());
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	railway.Accept(writer);
	auto* edits = getTerrainEditSystem();
	return std::to_string(m_scenery ? m_scenery->revision() : 0) + "/" +
		std::to_string(m_vegetation ? m_vegetation->revision() : 0) + "/" +
		std::to_string(m_water ? m_water->revision() : 0) + "/" +
		std::to_string(edits ? edits->currentRevision() : 0) + "/" +
		std::to_string(m_bookmarks.revision()) + "/" + buffer.GetString();
}

void GameWorld::autosave()
{
	if (m_loadFailed || !m_player || !m_scenery || !WorldStorage::validName(m_currWorldInfo.m_gameName))
		return;
	const auto key = snapshotKey();
	if (key == m_savedKey)
		return;
	const auto folder = Engine::shared()->getSavedDataDir() / "AutoSave" /
		std::filesystem::u8path(m_currWorldInfo.m_gameName);
	const auto slot = WorldStorage::next(folder);
	std::error_code error;
	if (std::filesystem::exists(slot / "meta.json", error))
		std::filesystem::remove(slot / "meta.json", error);
	if (error || !saveSnapshot(slot))
	{
		tlog("[error] failed to save automatic snapshot %s", slot.string().c_str());
		NotificationSystem::shared()->push(u8"自动保存失败，手动存档未改动", NotificationLevel::Warning);
		return;
	}
	m_savedKey = key;
	NotificationSystem::shared()->push(u8"世界已自动保存");
}

bool GameWorld::saveSnapshot(const std::filesystem::path& worldLocation)
{
	tlog("world location is %s", worldLocation.string().c_str());
	std::error_code fsError;
	std::filesystem::create_directories(worldLocation, fsError);
	if (fsError)
	{
		tlog("[error] failed to create world directory %s: %s",
			worldLocation.string().c_str(), fsError.message().c_str());
		return false;
	}

	//save static directory
	{
		std::filesystem::path staticObjPath = worldLocation / "StaticObj.json";
		rapidjson::Document doc;
		doc.SetObject();
		BuildingSystem::shared()->dumpStatic(doc, doc.GetAllocator());
		if (m_scenery)
		{
			rapidjson::Value objects;
			m_scenery->serialize(objects, doc.GetAllocator());
			doc.AddMember("Scenery", objects, doc.GetAllocator());
		}
		else if (std::filesystem::exists(staticObjPath))
		{
			auto original = Tfile::shared()->getJsonObject(staticObjPath.u8string());
			if (original.HasMember("Scenery"))
				doc.AddMember("Scenery", rapidjson::Value(original["Scenery"], doc.GetAllocator()), doc.GetAllocator());
		}
		if (m_vegetation)
		{
			rapidjson::Value vegetation;
			m_vegetation->serialize(vegetation, doc.GetAllocator());
			doc.AddMember("Vegetation", vegetation, doc.GetAllocator());
		}
		if (m_water)
		{
			rapidjson::Value water;
			m_water->serialize(water, doc.GetAllocator());
			doc.AddMember("Water", water, doc.GetAllocator());
		}
		if (!writeJsonFile(staticObjPath, doc))
		{
			return false;
		}
	}


	//save playerInfo
	if (!savePlayerInfo(worldLocation))
	{
		return false;
	}

	//save terrain
	if (!GameMap::shared()->serializeTerrainSnapshot((worldLocation / "Terrain.json").string(),
		(worldLocation / "TerrainPages.bin").string()))
	{
		tlog("[error] failed to save terrain snapshot");
		return false;
	}

	//save rail
	if (m_railSystem)
	{
		std::filesystem::path railPath = worldLocation / "Rail.json";
		rapidjson::Document doc;
		doc.SetObject();
		m_railSystem->syncStations();
		m_railSystem->serialize(doc, doc.GetAllocator());
		if (!writeJsonFile(railPath, doc))
		{
			return false;
		}
	}
	// Metadata is the commit marker for the load menu.
	const auto pending = worldLocation / "meta.pending";
	if (!m_currWorldInfo.save(pending.string()))
		return false;
	std::filesystem::rename(pending, worldLocation / "meta.json", fsError);
	return !fsError;
}

bool GameWorld::onKeyPress(int keyCode)
{
    switch (keyCode)
	{
    default:
        break;
    }
	return false;
}

bool GameWorld::onKeyRelease(int keyCode)
{
	switch (keyCode)
	{
	case TZW_KEY_F2:
		{
			ShaderMgr::shared()->reloadAllShaders();
		}
		break;
	case TZW_KEY_F3:
		{
			ScriptPyMgr::shared()->reload();
		}
		break;
	default: ;
	}
	return false;
}

void GameWorld::init()
{
	const std::filesystem::path savedData = Engine::shared()->getSavedDataDir();
	const std::filesystem::path legacy = Engine::shared()->getRootDir() / "Data/PlayerData";
	std::error_code error;
	if (!std::filesystem::exists(savedData, error) && !error && std::filesystem::exists(legacy, error))
		std::filesystem::rename(legacy, savedData, error);
	if (error)
		tlogError("Cannot migrate %s to %s: %s", legacy.u8string().c_str(), savedData.u8string().c_str(), error.message().c_str());

	m_mainMenu = GameUISystem::shared();
	m_mainMenu->init();
	GameState::shared()->addPlayerModeChangedListener([this](PlayerMode mode)
	{
		if (m_player)
			m_player->onPlayerModeChanged(mode);
	});
	m_mainMenu->hide();
    m_mainRoot = new Node();
	g_GetCurrScene()->addNode(m_mainRoot);
	WorkerThreadSystem::shared()->setLoadingTipsSetter(
		[](const std::string& tips) { LoadingUI::shared()->setTipsInfo(tips); });
	ScriptPyMgr::shared()->callFunPyVoid("tzw","tzw_on_game_ready");
	
}

GameWorld::GameWorld()
{
    EventMgr::shared()->addStandaloneEventListener(this);
	setIsSwallow(false);
    m_currentState = GAME_STATE_SPLASH;
}

GameWorld::~GameWorld()
{
	tlog("hello world");
}

bool GameWorld::savePlayerInfo(const std::filesystem::path& worldLocation)
{
	rapidjson::Document doc;
	doc.SetObject();
	auto camera = m_player->editorCamera();
	JsonUtility::shared()->addV3(doc, doc, "PlayerPos", camera->getPos());
	JsonUtility::shared()->addV4(doc, doc, "PlayerRot", camera->getRotateQ().toVec4());
	if (camera->mode() == EditorCamera::Mode::CityBuilder)
		doc.AddMember("BuilderFocusDistance", camera->focusDistance(), doc.GetAllocator());
	rapidjson::Value bookmarks;
	m_bookmarks.serialize(bookmarks, doc.GetAllocator());
	doc.AddMember("CameraBookmarks", bookmarks, doc.GetAllocator());
	return writeJsonFile(worldLocation / "player.json", doc);
}

void GameWorld::loadPlayerInfo()
{
	auto filePath = m_loadLocation / "player.json";
	rapidjson::Document doc = Tfile::shared()->getJsonObject(filePath.u8string());
	if (doc.HasMember("CameraBookmarks"))
		m_bookmarks.unserialize(doc["CameraBookmarks"]);
	m_player->setPos(JsonUtility::shared()->getV3(doc["PlayerPos"]));
	m_player->setRotateQ(JsonUtility::shared()->getV4(doc["PlayerRot"]));
	const float distance = doc.HasMember("BuilderFocusDistance") && doc["BuilderFocusDistance"].IsNumber()
		? doc["BuilderFocusDistance"].GetFloat() : 0.0f;
	m_player->enterBuilderView(distance);
}

std::filesystem::path GameWorld::getWorldLocation()
{
	return Engine::shared()->getSavedDataDir() / "Save" / std::filesystem::u8path(m_currWorldInfo.m_gameName);
}

void GameWorld::prepare()
{
	m_bookmarks = {};
	m_loadFailed = false;

	WorkerThreadSystem::shared()->pushMainThreadOrderWithLoading("Load Blocks",
		WorkerJob([&]()
	{
		GameItemMgr::shared()->loadFromFile("Blocks/Blocks.json");
	}));
	//load the BlockConfig

	WorkerThreadSystem::shared()->pushMainThreadOrderWithLoading("Init Physics",WorkerJob(
		[&]()
	{
		PhysicsMgr::shared()->start();
	}));
	WorkerThreadSystem::shared()->pushMainThreadOrderWithLoading("Init Data",
		WorkerJob([&]()
	{
		unloadGame();
	}));
	Tmisc::DurationBegin();
		//load Surface
	PartSurfaceMgr::shared()->loadFromFile("Some_surface_not_used_yet");
	
	WorkerThreadSystem::shared()->pushMainThreadOrderWithLoading("Init UI",
		WorkerJob([&]()
	{
		//init UI
		GameUISystem::shared()->initInGame();
	}));
}

GameUISystem *GameWorld::getMainMenu() const
{
    return m_mainMenu;
}

void GameWorld::unloadGame()
{
	auto& gi = GraphicsRenderer::shared()->renderSettings().sdfgi();
	gi.hasFocus = false;
	gi.freeze = false;
	gi.debugView = SDFGIDebugView::None;
	++gi.resetIndex;
	GameState::shared()->returnToBuilder();
	m_water.reset();
	m_vegetation.reset();
	m_sceneryVisuals.reset();
	m_scenery.reset();
	if (m_terrainRuntime)
	{
		m_terrainRuntime->clear();
		m_terrainRuntime.reset();
	}
	if (m_railSystem)
	{
		m_railSystem->clear();
		m_railSystem.reset();
	}
    m_mainRoot->purgeAllChildren();
}

int GameWorld::getCurrentState() const
{
    return m_currentState;
}

void GameWorld::setCurrentState(const int &currentState)
{
	m_currentState = currentState;
	if (currentState == GAME_STATE_RUNNING)
	{
		m_savedKey = snapshotKey();
		m_saveElapsed = 0;
		++GraphicsRenderer::shared()->renderSettings().sdfgi().resetIndex;
		GameState::shared()->returnToBuilder();
		m_mainMenu->refreshCursorAndCrosshair();
	}
}

Node *GameWorld::getMainRoot() const
{
    return m_mainRoot;
}

void GameWorld::setMainRoot(Node *mainRoot)
{
    m_mainRoot = mainRoot;
}

TerrainRuntime* GameWorld::terrainRuntime() const
{
	return m_terrainRuntime.get();
}

TerrainEditSystem* GameWorld::getTerrainEditSystem() const
{
	return m_terrainRuntime ? m_terrainRuntime->editSystem() : nullptr;
}

LayoutVegetation* GameWorld::vegetation() const
{
	return m_vegetation.get();
}

RailSystem* GameWorld::railSystem() const
{
	return m_railSystem.get();
}

} // namespace tzw
