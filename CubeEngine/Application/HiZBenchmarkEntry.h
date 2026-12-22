#pragma once

#include "EngineSrc/Engine/AppEntry.h"
#include "Math/vec3.h"
#include <filesystem>
#include <fstream>
#include <random>

class HiZBenchmarkEntry final : public tzw::AppEntry
{
public:
    HiZBenchmarkEntry(unsigned seed, const std::filesystem::path& captureDir);
    bool usesGameImGui() const override { return false; }
    void onStart() override;
    void onUpdate(float delta) override;
    void onExit() override {}

private:
    struct Counts
    {
        size_t gBuffer = 0;
        size_t total = 0;
    };
    float randomRange(float low, float high);
    void placeCamera();
    std::filesystem::path capturePath(bool enabled) const;
    void reportView();

    unsigned m_seed;
    std::mt19937 m_random;
    std::filesystem::path m_captureDir;
    std::ofstream m_csv;
    tzw::vec3 m_eye, m_target;
    int m_view = 0;
    int m_frame = 0;
    bool m_enabled = false;
    bool m_failed = false;
    Counts m_counts[2];
    size_t m_sumOff = 0, m_sumOn = 0;
};
