#pragma once

// Lets crafting stations use what is in the listed containers.
namespace S3::Crafting
{
    void InstallHooks();
    void Register();

    // Call when the usable containers, their contents or the settings change. Safe from any thread.
    void Invalidate();
}
