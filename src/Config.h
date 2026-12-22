#pragma once

namespace S3::Config
{
    enum class Source : std::int32_t
    {
        kAnywhere,
        kSameCell,
        kDistance,
        kNever
    };

    inline constexpr std::int32_t kMinDistance = 200;
    inline constexpr std::int32_t kMaxDistance = 2000;
    inline constexpr std::int32_t kDistanceStep = 50;

    inline std::atomic<Source>       source{ Source::kAnywhere };
    inline std::atomic<std::int32_t> distance{ 800 };

    void Load();
    void Save();
}
