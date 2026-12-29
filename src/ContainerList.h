#pragma once

// The home containers the player has put something in, and those the player unlinked. Saved with each playthrough.
namespace S3::ContainerList
{
    struct Entry
    {
        RE::FormID  id;
        std::string name;
        std::string cell;
    };

    void Register();
    void RegisterSerialization();

    // Call after a save has loaded.
    void KeepAllAvailable();

    std::vector<RE::FormID> GetAll();
    bool                    Contains(RE::FormID a_id);
    bool                    IsUnlinked(RE::FormID a_id);

    std::vector<Entry> GetLinked();
    std::vector<Entry> GetUnlinked();

    // Safe from any thread.
    void Unlink(RE::FormID a_id);
    void Link(RE::FormID a_id);
}
