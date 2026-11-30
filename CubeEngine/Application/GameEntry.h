#ifndef MYAPPDELEGATE_H
#define MYAPPDELEGATE_H
#include "EngineSrc/Engine/AppEntry.h"
#include <memory>

namespace tzw { class CubeEditor; }

#define GAME_MODE_PLAYGROUND 1
#define GAME_MODE_SIM 2

#define CURRGAME GAME_MODE_PLAYGROUND

class GameEntry :public tzw::AppEntry
{
public:
	explicit GameEntry(bool enableEditor = false);
    ~GameEntry() override;
    bool usesGameImGui() const override { return false; }
	void onStart() override;
	void onExit() override;
	void onUpdate(float delta) override;
private:
    std::unique_ptr<tzw::CubeEditor> m_editor;
	float m_ticks;
};


class TestVulkanEntry :public tzw::AppEntry
{
public:
	TestVulkanEntry();
    bool usesGameImGui() const override { return false; }
	void onStart() override;
	void onExit() override;
	void onUpdate(float delta) override;
private:
	float m_ticks;
};

class PTMEntry :public tzw::AppEntry
{
public:
	PTMEntry();
	void onStart() override;
	void onExit() override;
	void onUpdate(float delta) override;
private:
	float m_ticks;
};

class RLGameEntry :public tzw::AppEntry
{
public:
	RLGameEntry();
	void onStart() override;
	void onExit() override;
	void onUpdate(float delta) override;
private:
	float m_ticks;
};
#endif // MYAPPDELEGATE_H
