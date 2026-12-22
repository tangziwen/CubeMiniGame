#pragma once
#include "EngineSrc/Engine/AppEntry.h"
#include <filesystem>

class CornellBoxEntry : public tzw::AppEntry
{
public:
    explicit CornellBoxEntry(const std::filesystem::path& captureDir) : m_captureDir(captureDir) {}
    bool usesGameImGui() const override { return false; }
    void onStart() override;
    void onUpdate(float delta) override;
    void onExit() override {}

private:
    std::filesystem::path m_captureDir;
    int m_frame = 0;
};
