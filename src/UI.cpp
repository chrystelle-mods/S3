#include "UI.h"

#include <filesystem>

#include "Config.h"
#include "ContainerList.h"
#include "Crafting.h"
#include "Storage.h"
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

    // Containers grouped under their cell's name, each with a button on the right.
    void RenderContainers(std::vector<S3::ContainerList::Entry> a_entries, const char* a_empty, const char* a_button,
                          void (*a_action)(RE::FormID))
    {
        if (a_entries.empty()) {
            ImGui::TextWrapped("%s", a_empty);
            return;
        }
        std::ranges::sort(a_entries, [](const auto& a_left, const auto& a_right) {
            return std::tie(a_left.cell, a_left.name, a_left.id) < std::tie(a_right.cell, a_right.name, a_right.id);
        });

        const auto* style = ImGui::GetStyle();
        const float buttonWidth = ImGui::CalcTextSize(a_button).x + style->FramePadding.x * 2.0f;
        const std::string* cell = nullptr;
        for (const auto& entry : a_entries) {
            if (!cell || *cell != entry.cell) {
                if (cell) {
                    ImGui::Spacing();
                }
                cell = &entry.cell;
                ImGui::SeparatorText(entry.cell.c_str());
            }
            ImGui::PushID(static_cast<int>(entry.id));
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(entry.name.c_str());
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - buttonWidth);
            if (ImGui::Button(a_button)) {
                a_action(entry.id);
            }
            ImGui::PopID();
        }
    }

    void __stdcall RenderActive()
    {
        RenderContainers(S3::ContainerList::GetLinked(), "Any linked containers will be listed here.", "Unlink",
                         S3::ContainerList::Unlink);
    }

    void __stdcall RenderUnlinked()
    {
        RenderContainers(S3::ContainerList::GetUnlinked(), "Any unlinked containers will be listed here.", "Link",
                         S3::ContainerList::Link);
    }

    void __stdcall RenderHistory()
    {
        const auto lines = S3::Storage::GetHistory();
        if (lines.empty()) {
            ImGui::TextWrapped("Items moved by the last Store Items use will be listed here.");
            return;
        }
        for (const auto& line : lines) {
            ImGui::TextUnformatted(line.c_str());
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
        SKSEMenuFramework::AddSectionItem("Active Containers", RenderActive);
        SKSEMenuFramework::AddSectionItem("Unlinked Containers", RenderUnlinked);
        SKSEMenuFramework::AddSectionItem("History", RenderHistory);
    }
}
