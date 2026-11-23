#include "TerrainEditorImGuiView.h"

#include "2D/IMGUISystem.h"
#include "3D/Terrain/GameMap.h"
#include "Texture/TextureMgr.h"
#include "CubeGame/Editor/TerrainEditingController.h"

namespace tzw {

void TerrainEditorImGuiView::drawMainTab(EditorState& state, TerrainEditingController& controller)
{
	const float width = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
	drawToolButton(state, controller, u8"升高", TerrainToolAction::RaiseSurface, width);
	ImGui::SameLine();
	drawToolButton(state, controller, u8"降低", TerrainToolAction::LowerSurface, width);
	ImGui::SameLine();
	drawToolButton(state, controller, u8"取高平整", TerrainToolAction::Flatten, width);
	drawToolButton(state, controller, u8"平滑", TerrainToolAction::Smooth, width);
	ImGui::SameLine();
	drawToolButton(state, controller, u8"材质涂刷", TerrainToolAction::PaintSurface, width);
	ImGui::Separator();
	drawToolButton(state, controller, u8"球形挖去", TerrainToolAction::CarveSphere, width);
	ImGui::SameLine();
	drawToolButton(state, controller, u8"球形填土", TerrainToolAction::RaiseSphere, width);
	drawToolButton(state, controller, u8"盒形挖去", TerrainToolAction::CarveBox, width);
	ImGui::SameLine();
	drawToolButton(state, controller, u8"盒形填土", TerrainToolAction::RaiseBox, width);
}

void TerrainEditorImGuiView::drawParameterPanel(EditorState& state, TerrainEditingController& controller)
{
	if (!state.isTerrainActive())
	{
		ImGui::TextUnformatted(u8"未选择工具");
		return;
	}

	switch (state.terrainAction)
	{
	case TerrainToolAction::RaiseSurface:
	case TerrainToolAction::LowerSurface:
	case TerrainToolAction::Flatten:
	case TerrainToolAction::Smooth:
	case TerrainToolAction::CarveSphere:
	case TerrainToolAction::RaiseSphere:
		ImGui::SliderFloat(u8"半径", &controller.radius(), 0.1f, 10.0f, "%.1f");
		ImGui::SliderFloat(u8"强度", &controller.strength(), 0.0f, 1.0f, "%.2f");
		break;
	case TerrainToolAction::CarveBox:
	case TerrainToolAction::RaiseBox:
		ImGui::SliderFloat(u8"强度", &controller.strength(), 0.0f, 1.0f, "%.2f");
		ImGui::SliderFloat("Half X", &controller.boxHalfX(), 0.1f, 10.0f, "%.1f");
		ImGui::SliderFloat("Half Y", &controller.boxHalfY(), 0.1f, 10.0f, "%.1f");
		ImGui::SliderFloat("Half Z", &controller.boxHalfZ(), 0.1f, 10.0f, "%.1f");
		break;
	case TerrainToolAction::PaintSurface:
	{
		ImGui::SliderFloat(u8"半径", &controller.radius(), 0.1f, 10.0f, "%.1f");
		static auto* atlas = TextureMgr::shared()->getByPath("Texture/terrain_atlas.png");
		ImGui::Text(u8"材质 %d", controller.materialIndex());
		for (int i = 0; i < TerrainMaterialCount; ++i)
		{
			if (i % 8) ImGui::SameLine(0.f, 2.f);
			ImGui::PushID(i);
			const bool selected = i == controller.materialIndex();
			ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImVec4(0.1f, 0.8f, 0.75f, 1.f) : ImVec4(0.24f, 0.24f, 0.24f, 1.f));
			const float u = (i % 4) * 0.25f, v = (i / 4) * 0.25f;
			if (atlas && ImGui::ImageButton(reinterpret_cast<ImTextureID>(atlas->getTextureId()), ImVec2(23, 23),
				ImVec2(u + 0.015f, v + 0.015f), ImVec2(u + 0.235f, v + 0.235f), 2))
			{
				controller.materialIndex() = i;
			}
			ImGui::PopStyleColor();
			ImGui::PopID();
		}
		if (!atlas) ImGui::SliderInt(u8"材质编号", &controller.materialIndex(), 0, TerrainMaterialCount - 1);
		break;
	}
	case TerrainToolAction::None:
	default:
		break;
	}

	if (state.terrainAction == TerrainToolAction::Flatten)
	{
		ImGui::TextUnformatted(u8"按下取高，拖动平整");
		if (controller.hasTargetHeight()) ImGui::Text(u8"目标高度 %.2f", controller.targetHeight());
	}
	else
	{
		ImGui::TextUnformatted(u8"按住左键拖动笔刷");
	}

	if (ImGui::Button(u8"收起工具", ImVec2(-1.0f, 28.0f)))
	{
		state.clear();
	}
}

void TerrainEditorImGuiView::drawToolButton(EditorState& state, TerrainEditingController& controller,
	const char* label, TerrainToolAction action, float width)
{
	bool isSelected = controller.isActionSelected(state, action);
	if (isSelected)
	{
		ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.2f, 0.5f, 0.8f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.3f, 0.6f, 0.9f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.2f, 0.5f, 0.8f, 1.0f));
	}
	else
	{
		ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.2f, 0.2f, 0.2f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.3f, 0.3f, 0.3f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.25f, 0.25f, 0.25f, 1.0f));
	}

	if (ImGui::Selectable(label, isSelected, ImGuiSelectableFlags_None, ImVec2(width, 26.0f)))
	{
		if (isSelected)
		{
			state.clear();
		}
		else
		{
			controller.selectAction(state, action);
		}
	}

	ImGui::PopStyleColor(3);
}

} // namespace tzw
