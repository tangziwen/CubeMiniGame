#include "PainterUI.h"
#include "CubeGame/GameItemMgr.h"
#include "CubeGame/GameWorld.h"
#include "CubeGame/PartSurfaceMgr.h"
#include "Rendering/GraphicsRenderer.h"

namespace tzw
{
void PainterUI::fields(GUIWindow& f)
{
    auto* gun = GameWorld::shared()->getPlayer()->getPaintGun();
    auto& tabs = f.addTabs(
        "paintTabs",
        {{"color", u8"颜色"}, {"surface", u8"表面材质"}, {"template", u8"方块模板"}, {"terrain", u8"地形材质"}},
        85);
    if (tabs.selectedId() == "color")
    {
        f.addSlider("red", u8"红", gun->color.x, 0, 1, [gun](float v) { gun->color.x = v; });
        f.addSlider("green", u8"绿", gun->color.y, 0, 1, [gun](float v) { gun->color.y = v; });
        f.addSlider("blue", u8"蓝", gun->color.z, 0, 1, [gun](float v) { gun->color.z = v; });
        f.addSlider(
            "slot", u8"自定义色槽", float(m_customIndex + 1), 1, 8,
            [this](float v) { m_customIndex = int(std::round(v)) - 1; }, 0);
        f.addButton("store", u8"保存当前颜色", [this, gun] { m_custom[m_customIndex] = gun->color; });
        f.addButton("use", u8"使用色槽", [this, gun] { gun->color = m_custom[m_customIndex]; })
            .getLabel()
            ->setColor(vec4(m_custom[m_customIndex], 1));
        const vec3 colors[] = {{1, 1, 1},   {1, 0, 0},   {0, 1, 0},   {0, 0, 1},        {1, 1, 0},
                               {1, 0, 1},   {0, 1, 1},   {1, .7f, 0}, {.7f, 1, 0},      {1, 0, .7f},
                               {.7f, 0, 1}, {0, .7f, 1}, {0, 1, .7f}, {1, .752f, .796f}};
        const float factors[] = {1, .9f, .8f, .6f, .5f, .3f}, whites[] = {1, .8f, .6f, .45f, .2f, 0};
        std::vector<GUIChoice> swatches;
        for (int i = 0; i < std::size(colors); ++i)
            for (int j = 0; j < 6; ++j)
            {
                vec3 color = colors[i] * (i == 0 ? whites[j] : factors[j]);
                auto id = std::to_string(i + 1) + "-" + std::to_string(j + 1);
                GUIChoice sample{id, "", [gun, color] { gun->color = color; }};
                sample.swatch = vec4(color, 1);
                swatches.push_back(std::move(sample));
            }
        f.addGrid("swatches", std::move(swatches), 48);
    }
    else if (tabs.selectedId() == "surface")
    {
        f.addCheckBox("surface", u8"启用表面修改", gun->m_enableSurfaceChanged,
                      [gun](bool active) { gun->m_enableSurfaceChanged = active; });
        std::vector<GUIChoice> surfaces;
        for (int i = 0; i < PartSurfaceMgr::shared()->getItemAmount(); ++i)
        {
            auto* surface = PartSurfaceMgr::shared()->getItemByIndex(i);
            surfaces.push_back(
                {surface->getName(), surface->getName(), [gun, surface] { gun->m_surface = surface; }});
        }
        f.addList("surfaces", std::move(surfaces), gun->m_surface ? gun->m_surface->getName() : std::string{});
    }
    else if (tabs.selectedId() == "template")
    {
        f.addTextInput("name", u8"唯一名称", m_name, [this](const std::string& v) { m_name = v; });
        f.addTextInput("title", u8"显示名称", m_title, [this](const std::string& v) { m_title = v; });
        f.addButton("make", u8"制作模板",
                    [this, gun]
                    {
                        auto* source = GameItemMgr::shared()->getItem(m_templateItem);
                        if (!source || !gun->m_surface || m_name.empty())
                            return;
                        auto* item = new GameItem(*source);
                        item->m_name = m_name;
                        item->m_desc = m_title;
                        item->m_tintColor = gun->color;
                        item->m_surfaceName = gun->m_surface->getName();
                        auto* part = new GamePart();
                        part->initFromItem(item);
                        item->m_thumbNail = new ThumbNail(part->getNode());
                        GraphicsRenderer::shared()->updateThumbNail(item->m_thumbNail);
                        GameItemMgr::shared()->pushItem(item);
                    })
            .setEnable(gun->m_surface && !m_name.empty());
        std::vector<GUIChoice> templates;
        for (auto* item : GameItemMgr::shared()->getItemList())
            if (!item->isSpecialFunctionItem())
                templates.push_back({item->m_name, item->m_desc, [this, item]
                                     {
                                         m_templateItem = item->m_name;
                                         m_name = item->m_name + "_New";
                                         m_title = item->m_desc + "_New";
                                     }});
        f.addList("templates", std::move(templates), m_templateItem);
    }
    else
    {
        std::vector<GUIChoice> materials;
        for (int i = 0; i < 16; ++i)
            materials.push_back(
                {std::to_string(i), u8"材质 " + std::to_string(i), [gun, i] { gun->m_matIndex = i; }});
        f.addGrid("terrainMaterials", std::move(materials), 72, std::to_string(gun->m_matIndex));
    }
}
}
