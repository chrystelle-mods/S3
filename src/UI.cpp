#include "UI.h"

#include <filesystem>

#include "Config.h"
#include "Crafting.h"
#include "SKSEMenuFramework.h"

namespace ImGui = ImGuiMCP;

namespace
{
    void __stdcall RenderSettings()
    {
        using namespace S3;

        ImGui::TextWrapped("Choose where crafting stations can pull materials from. "
                           "This does not affect the Store Items power.");
        ImGui::Spacing();

        constexpr const char* options[]{ "From anywhere", "From same cell", "Within set distance", "Never" };
        auto                  source = static_cast<int>(Config::source.load());
        if (ImGui::Combo("Pull materials", &source, options, static_cast<int>(std::size(options)))) {
            Config::source = static_cast<Config::Source>(source);
            Config::Save();
            Crafting::Invalidate();
        }

        if (Config::source.load() == Config::Source::kDistance) {
            ImGui::Spacing();
            ImGui::SeparatorText("Distance");
            int distance = Config::distance.load();
            if (ImGui::SliderInt("units", &distance, Config::kMinDistance, Config::kMaxDistance)) {
                distance = (distance + Config::kDistanceStep / 2) / Config::kDistanceStep * Config::kDistanceStep;
                distance = std::clamp(distance, Config::kMinDistance, Config::kMaxDistance);
                if (distance != Config::distance.load()) {
                    Config::distance = distance;
                    Config::Save();
                    Crafting::Invalidate();
                }
            }
        }
    }
}

namespace S3::UI
{
    void Register()
    {
        if (!SKSEMenuFramework::IsInstalled()) {
            logger::info("SKSE Menu Framework is not installed, so there is no settings page");
            return;
        }
        SKSEMenuFramework::SetSection("Skyrim Simple Storage");
        SKSEMenuFramework::AddSectionItem("Settings", RenderSettings);
    }
}
