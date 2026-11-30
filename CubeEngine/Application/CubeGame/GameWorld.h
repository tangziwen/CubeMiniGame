#ifndef TZW_CHUNKMGR_H
#define TZW_CHUNKMGR_H

#include <filesystem>

#include "EngineSrc/CubeEngine.h"
#include "CubePlayer.h"
#include "GameUISystem.h"
#include "EngineSrc/3D/Terrain/GameMapConfig.h"
#include <memory>
#include "EngineSrc/3D/Terrain/TerrainRuntime.h"
namespace tzw {

class TerrainEditSystem;
class RailSystem;
class LayoutVegetation;

#define GAME_STATE_MAIN_MENU 0
#define GAME_STATE_RUNNING 1
#define GAME_STATE_SPLASH 2


struct WorldInfo
{
    int m_gameMode = 1;
	char m_gameName[64] = "World";
	int m_terrainProceduralType = 1;
	int m_proceduralSeed = 1337;
	bool save(std::string filepath);
	void load(std::string filepath);
};

class GameWorld : public EventListener
{
public:
    static GameWorld * shared();
    void createWorld(Scene* scene, int widthVoxels, int depthVoxels, int heightVoxels, float ratio);
	void createWorldFromFile(Scene* scene, int widthVoxels, int depthVoxels, int heightVoxels, float ratio, std::string filePath);
    vec3 worldToGrid(vec3 world);
    vec3 gridToChunk(vec3 grid);
    CubePlayer *getPlayer() const;
    void setPlayer(CubePlayer *player);
	void onFrameUpdate(float delta) override;
    void startGame(WorldInfo worldInfo);
	void loadGame(std::string filePath);
	void saveGame(std::string filePath);
	bool onKeyPress(int keyCode) override;
	bool onKeyRelease(int keyCode) override;
    GameUISystem *getMainMenu() const;
    void unloadGame();
    int getCurrentState() const;
    void setCurrentState(const int &currentState);
    Node *getMainRoot() const;
    void setMainRoot(Node *mainRoot);
	TerrainRuntime* terrainRuntime() const;
	TerrainEditSystem* getTerrainEditSystem() const;
	RailSystem* railSystem() const;
	LayoutVegetation* vegetation() const;
	void init();
    virtual ~GameWorld();
	bool savePlayerInfo();
	void loadPlayerInfo();
private:
	std::filesystem::path getWorldLocation();
    Node * m_mainRoot;
    int m_currentState;
    int m_width, m_depth, m_height;
    Scene  * m_scene;
    CubePlayer * m_player = nullptr;
    static GameWorld *m_instance;
    GameWorld();
    GameUISystem * m_mainMenu;
	void prepare();
	WorldInfo m_currWorldInfo;

	std::unique_ptr<TerrainRuntime> m_terrainRuntime;
	std::unique_ptr<RailSystem> m_railSystem;
	std::unique_ptr<LayoutVegetation> m_vegetation;
};

} // namespace tzw

#endif // TZW_CHUNKMGR_H
