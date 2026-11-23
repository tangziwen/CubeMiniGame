#pragma once
#include "EngineSrc/Base/Singleton.h"
#include <functional>
#include <vector>

namespace tzw
{

enum class PlayerMode
{
	Builder,
	Avatar,
};

class GameState : public Singleton<GameState>
{
public:
	PlayerMode getPlayerMode() const;
	void enterAvatar();
	void returnToBuilder();
	void addPlayerModeChangedListener(std::function<void(PlayerMode)> listener);

	std::function<void(PlayerMode)> onPlayerModeChanged;

private:
	void setPlayerMode(PlayerMode mode);
	PlayerMode m_playerMode = PlayerMode::Builder;
	std::vector<std::function<void(PlayerMode)>> m_playerModeChangedListeners;
};

} // namespace tzw
