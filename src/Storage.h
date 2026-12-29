#pragma once

namespace S3::Storage
{
    // Moves matching items from the player into the containers of the player's current home, and notifies.
    void StoreMatchingItems();

    // One line per stack moved by the last use of the power. Safe from any thread.
    std::vector<std::string> GetHistory();
    void                     ClearHistory();
}
