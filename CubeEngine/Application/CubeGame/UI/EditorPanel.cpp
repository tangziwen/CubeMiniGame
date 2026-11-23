#include "EditorPanel.h"

#include "2D/IMGUISystem.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/GameState.h"
#include "CubeGame/Editor/BulldozerTarget.h"
#include "EngineSrc/Game/EditorCamera.h"
#include "Event/EventMgr.h"

namespace tzw
{
	namespace
	{
		vec2 toScreenPosition(vec2 eventPosition)
		{
			return vec2(eventPosition.x, Engine::shared()->windowHeight() - eventPosition.y);
		}

		const int TerrainTabIndex = 0;
		const int PlacementTabIndex = 1;
		const int VegetationTabIndex = 2;
		const int RailTabIndex = 3;
	}

	void EditorPanel::drawCameraModeCombo()
	{
		auto player = GameWorld::shared()->getPlayer();
		EditorCamera* camera = player ? player->editorCamera() : nullptr;
		if (!camera)
		{
			ImGui::TextUnformatted("Camera Mode");
			ImGui::TextUnformatted("No editor camera");
			return;
		}

		const char* items[] = { u8"自由镜头", u8"建造镜头" };
		int currentItem = camera->mode() == EditorCamera::Mode::CityBuilder ? 1 : 0;
		if (ImGui::BeginCombo(u8"镜头", items[currentItem], 0))
		{
			for (int n = 0; n < 2; ++n)
			{
				const bool isSelected = currentItem == n;
				if (ImGui::Selectable(items[n], isSelected))
				{
					currentItem = n;
					camera->setMode(n == 1 ? EditorCamera::Mode::CityBuilder : EditorCamera::Mode::Free);
				}
				if (isSelected)
				{
					ImGui::SetItemDefaultFocus();
				}
			}
			ImGui::EndCombo();
		}
		if (camera->mode() == EditorCamera::Mode::CityBuilder)
		{
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip(u8"右键拖动平移，中键拖动旋转或俯仰，滚轮缩放。\nWASD 平移，Q/E 旋转，R/F 俯仰，X 拉近，Y/Z 拉远。");
			ImGui::Checkbox(u8"边缘滚动", &camera->edgeScrolling);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip(u8"光标靠近窗口边缘时平移地图");
		}
	}

	void EditorPanel::drawCameraModeWindow(vec2 screenSize)
	{
		ImGui::SetNextWindowPos(
			ImVec2(15.0f, screenSize.y - 15.0f),
			ImGuiCond_Always,
			ImVec2(0.0f, 1.0f));
		ImGui::SetNextWindowSize(ImVec2(220.0f, 74.0f), ImGuiCond_Always);
		ImGui::Begin("EditorCameraMode", nullptr,
			ImGuiWindowFlags_NoDecoration
			| ImGuiWindowFlags_NoMove
			| ImGuiWindowFlags_NoScrollbar
			| ImGuiWindowFlags_NoSavedSettings);
		drawCameraModeCombo();
		ImGui::End();
	}

	void EditorPanel::drawParameterPanel()
	{
		EditorState& state = m_editorController.state();
		if (state.module == EditorModuleId::Bulldozer)
		{
			ImGui::TextUnformatted(u8"推土机");
			ImGui::TextWrapped(u8"指向物件查看拆除目标，左键拆除。按 B 或 Esc 收起工具。");
			return;
		}
		if (state.module == EditorModuleId::Terrain)
		{
			m_terrainView.drawParameterPanel(state, m_editorController.terrain());
		}
		else if (state.module == EditorModuleId::Rail)
		{
			m_railView.drawParameterPanel(state, m_editorController.rail());
		}
		else
		{
			ImGui::TextUnformatted(u8"未选择工具");
		}
	}

	void EditorPanel::drawParameterWindow(vec2 screenSize)
	{
		if (m_editorController.state().module == EditorModuleId::None)
		{
			return;
		}

		ImGui::SetNextWindowPos(
			ImVec2(15.0f, screenSize.y - 96.0f),
			ImGuiCond_Always,
			ImVec2(0.0f, 1.0f));
		ImGui::SetNextWindowSize(ImVec2(300.0f, 260.0f), ImGuiCond_Always);
		ImGui::Begin("EditorParameter", nullptr,
			ImGuiWindowFlags_NoTitleBar
			| ImGuiWindowFlags_NoResize
			| ImGuiWindowFlags_NoCollapse
			| ImGuiWindowFlags_NoMove
			| ImGuiWindowFlags_NoSavedSettings);
		drawParameterPanel();
		ImGui::End();
	}

	void EditorPanel::drawIMGUI(bool* isOpen)
	{
		(void)isOpen;
		vec2 screenSize = Engine::shared()->winSize();
		drawCameraModeWindow(screenSize);
		drawParameterWindow(screenSize);

		float yOffset = 15.0f;
		ImVec2 window_pos = ImVec2(screenSize.x / 2.0f, screenSize.y - yOffset);
		ImVec2 window_pos_pivot = ImVec2(0.5f, 1.0f);

		ImGui::SetNextWindowPos(window_pos, ImGuiCond_Always, window_pos_pivot);
		ImGui::SetNextWindowSize(ImVec2(280.0f, 236.0f), ImGuiCond_Always);
		ImGui::Begin("Editor", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);

		bool bulldozing = m_editorController.state().module == EditorModuleId::Bulldozer;
		if (ImGui::Selectable(u8"推土机  [B]", bulldozing))
			toggleBulldozer();

		if (ImGui::BeginTabBar("EditorTabBar", ImGuiTabBarFlags_None))
		{
			if (ImGui::BeginTabItem(u8"地形"))
			{
				m_editorController.switchToTab(TerrainTabIndex, EditorModuleId::Terrain);
				m_terrainView.drawMainTab(m_editorController.state(), m_editorController.terrain());
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem(u8"建筑与景物"))
			{
				m_editorController.switchToTab(PlacementTabIndex, EditorModuleId::Placement);
				ImGui::TextUnformatted(u8"建筑与景物摆放尚未开放");
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem(u8"植被"))
			{
				m_editorController.switchToTab(VegetationTabIndex, EditorModuleId::None);
				ImGui::TextUnformatted(u8"植被摆放尚未开放");
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem(u8"铁路"))
			{
				m_editorController.switchToTab(RailTabIndex, EditorModuleId::Rail);
				m_railView.drawMainTab(m_editorController.state(), m_editorController.rail(), m_inspectPanel);
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}

		ImGui::End();

		m_railView.drawFloatingWindows(m_editorController.state(), m_editorController.rail(), m_inspectPanel);
		m_inspectPanel.draw(GameWorld::shared()->railSystem());
		if (m_editorController.state().module == EditorModuleId::Bulldozer && !ImGui::GetIO().WantCaptureMouse
			&& !GameUISystem::shared()->isNeedShowWindow())
		{
			const auto target = BulldozerTarget::pick(Engine::shared()->getMousePos());
			const std::string label = target.label();
			if (!label.empty())
				ImGui::SetTooltip("%s", label.c_str());
		}
	}

	void EditorPanel::toggleBulldozer()
	{
		auto& state = m_editorController.state();
		const bool activate = state.module != EditorModuleId::Bulldozer;
		state.clear();
		if (activate)
			state.module = EditorModuleId::Bulldozer;
	}

	bool EditorPanel::onKeyRelease(int keyCode)
	{
		if (GameState::shared()->getPlayerMode() != PlayerMode::Builder || GameUISystem::shared()->isNeedShowWindow()
			|| GameWorld::shared()->getCurrentState() != GAME_STATE_RUNNING || EditorCamera::isInputBlocked())
			return false;
		if (keyCode == TZW_KEY_B)
		{
			toggleBulldozer();
			return true;
		}
		if (keyCode == TZW_KEY_ESCAPE && m_editorController.state().module != EditorModuleId::None)
		{
			m_editorController.state().clear();
			return true;
		}
		return false;
	}

	void EditorPanel::onFrameUpdate(float delta)
	{
		m_editorController.onFrameUpdate(delta);
	}

	bool EditorPanel::onMousePress(int button, vec2 pos)
	{
		return m_editorController.onMousePress(button, toScreenPosition(pos), m_inspectPanel);
	}

	bool EditorPanel::onMouseMove(vec2 pos)
	{
		m_editorController.terrain().dragTo(m_editorController.state(), toScreenPosition(pos), false);
		return false;
	}

	bool EditorPanel::onMouseRelease(int button, vec2 pos)
	{
		if (button == TZW_MOUSE_BUTTON_RIGHT && GameState::shared()->getPlayerMode() == PlayerMode::Builder
			&& !GameUISystem::shared()->isNeedShowWindow())
		{
			return m_editorController.rail().handleSecondaryClick(m_editorController.state());
		}
		if (button == TZW_MOUSE_BUTTON_LEFT)
		{
			m_editorController.terrain().dragTo(m_editorController.state(), toScreenPosition(pos), true);
		}
		return false;
	}

	EditorPanel::EditorPanel():m_onCreate(nullptr)
	{
		setStandaloneEventPriority(100);
		EventMgr::shared()->addStandaloneEventListener(this);
	}

	void EditorPanel::prepare()
	{
		m_editorController.state().clear();
		m_inspectPanel.close();
	}

}
