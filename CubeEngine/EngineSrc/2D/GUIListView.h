#ifndef TZW_GUILISTVIEW_H
#define TZW_GUILISTVIEW_H

#include "GUIChoiceGroup.h"
#include "GUIListViewItem.h"
#include <memory>

namespace tzw
{
class GUIListView : public GUIChoiceGroup, public EventListener
{
  public:
    static GUIListView* create()
    {
        return new GUIListView();
    }
    static GUIListView* create(vec2 size);
    ~GUIListView() override;
    void addItem(GUIListViewItem* item);
    GUIListViewItem* add(std::string name, std::function<void(GUIListViewItem*)> callback = {});
    void nextPage();
    void prevPage();
    void updateForPage();
    void finalize();
    void setContentSize(const vec2& size) override;
    bool onMousePress(int button, vec2 pos) override;
    bool onMouseRelease(int button, vec2 pos) override;

  private:
    static constexpr int PageSize = 10;
    std::vector<GUIListViewItem*> m_entries;
    std::vector<std::unique_ptr<GUIListViewItem>> m_ownedEntries;
    GUIFrame* m_background = nullptr;
    Button* m_previous = nullptr;
    Button* m_next = nullptr;
    int m_page = 0;
    bool m_pressedBackground = false;
};
}
#endif
