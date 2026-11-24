#include "CubeEditor.h"
#include "2D/imgui.h"
#include "Engine/Engine.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <typeinfo>

namespace tzw
{
namespace
{
constexpr float kDivider = 6;
constexpr float kViewHeader = 48;

void beginPanel(const char* name, ImVec2 origin, ImVec2 size, ImGuiWindowFlags flags = 0)
{
    ImGui::SetNextWindowPos(origin);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin(name, nullptr, flags | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
}

std::string nodeType(const Node& node)
{
    std::string type = typeid(node).name();
    auto prefix = type.rfind("::");
    if (prefix != std::string::npos) return type.substr(prefix + 2);
    return type;
}
}

CubeEditor::~CubeEditor()
{
    if (m_context) ImGui::DestroyContext(m_context);
}

void CubeEditor::drawObjectsPanel()
{
    if (m_scene) drawNode(m_scene->root());
}

void CubeEditor::drawNode(Node* node)
{
    const auto count = node->getChildrenAmount();
    auto flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
    if (!count) flags |= ImGuiTreeNodeFlags_Leaf;
    if (node == m_scene->root()) flags |= ImGuiTreeNodeFlags_DefaultOpen;
    if (!m_selection.empty() && node == m_selection.back()) flags |= ImGuiTreeNodeFlags_Selected;
    std::string name = node->getName();
    if (name.empty() || name == "default") name = nodeType(*node);
    const bool open = ImGui::TreeNodeEx(node, flags, "%s", name.c_str());
    if (ImGui::IsItemClicked())
    {
        m_selection.clear();
        for (auto ancestor = node; ancestor; ancestor = ancestor->getParent())
            m_selection.push_back(ancestor);
        std::reverse(m_selection.begin(), m_selection.end());
    }
    if (open)
    {
        for (size_t i = 0; i < count; ++i) drawNode(node->getChildByIndex(i));
        ImGui::TreePop();
    }
}

Node* CubeEditor::selectedNode() const
{
    if (!m_scene || m_selection.empty() || m_selection.front() != m_scene->root()) return nullptr;
    auto parent = m_scene->root();
    for (size_t i = 1; i < m_selection.size(); ++i)
    {
        Node* child = nullptr;
        for (size_t j = 0; j < parent->getChildrenAmount(); ++j)
        {
            auto candidate = parent->getChildByIndex(j);
            if (candidate == m_selection[i])
            {
                child = candidate;
                break;
            }
        }
        if (!child) return nullptr;
        parent = child;
    }
    return parent;
}

CubeEditor::Divider CubeEditor::dividerAt(vec2 pos) const
{
    if (pos.x >= m_left && pos.x < m_left + kDivider) return Divider::Left;
    if (pos.x >= m_right && pos.x < m_right + kDivider) return Divider::Right;
    if (pos.x > m_left && pos.x < m_right && pos.y >= m_top && pos.y < m_top + kDivider) return Divider::Bottom;
    return Divider::None;
}

void CubeEditor::onHostButton(int button, bool down, vec2 pos)
{
    if (button != 0) return;
    if (down)
    {
        m_drag = dividerAt(pos);
        if (m_drag == Divider::Left) m_dragOffset = pos.x - m_left;
        if (m_drag == Divider::Right) m_dragOffset = pos.x - m_right;
        if (m_drag == Divider::Bottom) m_dragOffset = pos.y - m_top;
    }
    else
    {
        if (m_drag != Divider::None) applyDrag(pos, Engine::shared()->framebufferSize());
        m_drag = Divider::None;
    }
}

void CubeEditor::applyDrag(vec2 mouse, vec2 size)
{
    if (size.x <= 0 || size.y <= 0) return;
    if (m_drag == Divider::Left)
        m_leftFraction = std::clamp((mouse.x - m_dragOffset) / size.x, 0.10f, m_rightFraction - 0.25f);
    else if (m_drag == Divider::Right)
        m_rightFraction = std::clamp((mouse.x - m_dragOffset) / size.x, m_leftFraction + 0.25f, 0.90f);
    else if (m_drag == Divider::Bottom)
        m_topFraction = std::clamp((mouse.y - m_dragOffset) / size.y, 0.25f, 0.90f);
}

void CubeEditor::updateLayout(vec2 size)
{
    if (size.x <= 0 || size.y <= 0) return;
    auto engine = Engine::shared();
    const auto mouse = engine->windowMousePos();
    if (m_drag != Divider::None) applyDrag(mouse, size);
    m_left = std::round(size.x * m_leftFraction);
    m_right = std::round(size.x * m_rightFraction);
    m_top = std::round(size.y * m_topFraction);
    m_hover = hasGameFocus() && engine->isUnlimitedCursorRequested() ? Divider::None : dividerAt(mouse);
    const vec2 origin(m_left + kDivider + 1, kViewHeader);
    setImageRect(origin, vec2(std::max(1.0f, m_right - 1 - origin.x),
                              std::max(1.0f, m_top - 1 - origin.y)));
}

void CubeEditor::drawViewPanel(DeviceTexture* gameFrame)
{
    const auto size = imageSize();
    ImGui::TextDisabled("%d x %d    %s", static_cast<int>(size.x), static_cast<int>(size.y),
        hasGameFocus() ? "F8 to release" : "Click to play");
    const auto origin = imageOrigin();
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y));
    if (gameFrame) ImGui::Image(gameFrame, ImVec2(size.x, size.y));
}

void CubeEditor::drawDetailPanel()
{
    auto node = selectedNode();
    if (!node)
    {
        m_selection.clear();
        ImGui::TextDisabled("Select a node.");
        return;
    }
    ImGui::TextWrapped("%s", node->getName().c_str());
    ImGui::TextDisabled("%s", nodeType(*node).c_str());
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const auto show = [](const char* label, vec3 value)
        {
            ImGui::TextDisabled("%s", label);
            ImGui::Text("%.2f   %.2f   %.2f", value.x, value.y, value.z);
        };
        show("Position", node->getPos());
        show("Rotation", node->getRotateE());
        show("Scale", node->getScale());
    }
}

ImDrawData* CubeEditor::drawHost(Scene* scene, DeviceTexture* gameFrame)
{
    if (m_scene != scene)
    {
        m_scene = scene;
        m_selection.clear();
    }
    auto gameContext = ImGui::GetCurrentContext();
    if (!m_context)
    {
        m_context = ImGui::CreateContext(ImGui::GetIO().Fonts);
        ImGui::SetCurrentContext(m_context);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
        ImGui::StyleColorsDark();
        auto& style = ImGui::GetStyle();
        style.WindowRounding = 0;
        style.WindowMinSize = ImVec2(1, 1);
        style.WindowPadding = ImVec2(8, 6);
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.095f, 0.105f, 0.12f, 1);
        style.Colors[ImGuiCol_TitleBg] = ImVec4(0.14f, 0.15f, 0.17f, 1);
        style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.19f, 0.23f, 0.28f, 1);
    }
    ImGui::SetCurrentContext(m_context);
    auto engine = Engine::shared();
    auto& io = ImGui::GetIO();
    const auto size = engine->framebufferSize();
    const auto mouse = engine->windowMousePos();
    io.DisplaySize = ImVec2(size.x, size.y);
    io.DeltaTime = std::max(engine->deltaTime(), 0.0001f);
    io.MousePos = ImVec2(mouse.x, mouse.y);
    for (int i = 0; i < 3; ++i)
    {
        bool clicked = takeHostButtonPress(i);
        io.MouseDown[i] = clicked || (!hasGameFocus() && engine->windowMouseButton(i));
    }
    const auto wheel = takeHostScroll();
    io.MouseWheel = wheel.y;
    io.MouseWheelH = wheel.x;
    ImGui::NewFrame();
    const auto bar = [&](Divider divider, ImVec2 p0, ImVec2 p1)
    {
        const auto color = (m_drag == divider || m_hover == divider) ?
            IM_COL32(74, 128, 173, 255) : IM_COL32(45, 51, 59, 255);
        ImGui::GetBackgroundDrawList()->AddRectFilled(p0, p1, color);
    };
    bar(Divider::Left, ImVec2(m_left, 0), ImVec2(m_left + kDivider, size.y));
    bar(Divider::Right, ImVec2(m_right, 0), ImVec2(m_right + kDivider, size.y));
    bar(Divider::Bottom, ImVec2(m_left + kDivider, m_top), ImVec2(m_right, m_top + kDivider));
    const float center = m_left + kDivider;
    const float middle = m_right - center;
    beginPanel("Objects", ImVec2(0, 0), ImVec2(m_left, size.y));
    drawObjectsPanel();
    ImGui::End();
    // Image touches the content edges; reserve the fixed header for input and extent feedback.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    beginPanel("Viewport", ImVec2(center, 0), ImVec2(middle, m_top),
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    drawViewPanel(gameFrame);
    ImGui::End();
    ImGui::PopStyleVar();
    beginPanel("Details", ImVec2(m_right + kDivider, 0), ImVec2(size.x - m_right - kDivider, size.y));
    drawDetailPanel();
    ImGui::End();
    beginPanel("Console", ImVec2(center, m_top + kDivider), ImVec2(middle, size.y - m_top - kDivider));
    ImGui::TextDisabled("Console output is not connected.");
    ImGui::End();
    ImGui::Render();
    auto data = ImGui::GetDrawData();
    ImGui::SetCurrentContext(gameContext);
    return data;
}
}
