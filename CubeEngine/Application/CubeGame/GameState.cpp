#include "GameState.h"

namespace tzw
{

PlayerMode GameState::getPlayerMode() const
{
	return m_playerMode;
}

void GameState::setPlayerMode(PlayerMode mode)
{
	if (m_playerMode == mode)
		return;
	m_playerMode = mode;
	for (auto& listener : m_playerModeChangedListeners)
	{
		if (listener)
			listener(mode);
	}
	if (onPlayerModeChanged)
		onPlayerModeChanged(mode);
}

void GameState::enterAvatar()
{
	setPlayerMode(PlayerMode::Avatar);
}

void GameState::returnToBuilder()
{
	setPlayerMode(PlayerMode::Builder);
}

void GameState::addPlayerModeChangedListener(std::function<void(PlayerMode)> listener)
{
	m_playerModeChangedListeners.push_back(listener);
}

} // namespace tzw
