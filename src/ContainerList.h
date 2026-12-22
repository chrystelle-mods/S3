#pragma once

// The home containers the player has put something in. Saved with each playthrough.
namespace S3::ContainerList
{
    void Register();
    void RegisterSerialization();

    // Call after a save has loaded.
    void KeepAllAvailable();

    std::vector<RE::FormID> GetAll();
    bool                    Contains(RE::FormID a_id);
}
