#include "Config.h"

namespace
{
    constexpr auto kPath = L"Data/SKSE/Plugins/SkyrimSimpleStorage.ini";
    constexpr auto kSection = "Settings";
    constexpr auto kSourceKey = "PullMaterials";
    constexpr auto kDistanceKey = "Distance";

    constexpr std::array kSourceNames{ "Anywhere"sv, "SameCell"sv, "Distance"sv, "Never"sv };
}

namespace S3::Config
{
    void Load()
    {
        std::ifstream file(kPath);
        std::string   line;
        while (std::getline(file, line)) {
            std::erase_if(line, [](unsigned char a_char) { return std::isspace(a_char); });
            const auto split = line.find('=');
            if (split == std::string::npos) {
                continue;
            }
            const auto key = line.substr(0, split);
            const auto value = line.substr(split + 1);
            if (key == kSourceKey) {
                if (const auto it = std::ranges::find(kSourceNames, value); it != kSourceNames.end()) {
                    source = static_cast<Source>(std::distance(kSourceNames.begin(), it));
                }
            } else if (key == kDistanceKey) {
                std::int32_t number = 0;
                if (std::from_chars(value.data(), value.data() + value.size(), number).ec == std::errc{}) {
                    distance = std::clamp(number, kMinDistance, kMaxDistance);
                }
            }
        }
        logger::info("Settings: {} = {}, {} = {}", kSourceKey, kSourceNames[static_cast<std::size_t>(source.load())],
                     kDistanceKey, distance.load());
    }

    void Save()
    {
        std::ofstream file(kPath, std::ios::trunc);
        if (!file) {
            logger::error("Could not save the settings");
            return;
        }
        file << '[' << kSection << "]\n"
             << kSourceKey << " = " << kSourceNames[static_cast<std::size_t>(source.load())] << '\n'
             << kDistanceKey << " = " << distance.load() << '\n';
    }
}
