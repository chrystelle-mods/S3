#include "Storage.h"

#include "ContainerList.h"
#include "Home.h"

namespace
{
    std::mutex               historyLock;
    std::vector<std::string> history;

    bool IsStorable(RE::TESBoundObject& a_object)
    {
        return a_object.GetPlayable() && !a_object.IsGold() && !a_object.IsLockpick() && !a_object.IsKey();
    }

    // Worn, tempered, enchanted or renamed pieces stay with the player.
    bool StaysWithPlayer(const RE::ExtraDataList& a_extra)
    {
        if (a_extra.HasType(RE::ExtraDataType::kWorn) || a_extra.HasType(RE::ExtraDataType::kWornLeft) ||
            a_extra.HasType(RE::ExtraDataType::kEnchantment) ||
            a_extra.HasType(RE::ExtraDataType::kTextDisplayData)) {
            return true;
        }
        const auto* health = a_extra.GetByType<RE::ExtraHealth>();
        return health && health->health > 1.0f;
    }

    std::int32_t MoveItem(RE::PlayerCharacter* a_player, RE::TESBoundObject* a_object, std::int32_t a_count,
                          const RE::InventoryEntryData& a_entry, RE::TESObjectREFR* a_container)
    {
        std::int32_t                                             plain = a_count;
        std::vector<std::pair<RE::ExtraDataList*, std::int32_t>> pieces;
        if (a_entry.extraLists) {
            for (auto* extra : *a_entry.extraLists) {
                if (!extra) {
                    continue;
                }
                const auto count = extra->GetCount();
                plain -= count;
                if (!StaysWithPlayer(*extra)) {
                    pieces.emplace_back(extra, count);
                }
            }
        }

        std::int32_t moved = 0;
        const auto   move = [&](std::int32_t a_number, RE::ExtraDataList* a_extra) {
            if (a_number > 0) {
                a_player->RemoveItem(a_object, a_number, RE::ITEM_REMOVE_REASON::kStoreInContainer, a_extra,
                                       a_container);
                moved += a_number;
            }
        };
        for (const auto& [extra, count] : pieces) {
            move(count, extra);
        }
        move(plain, nullptr);
        return moved;
    }
}

namespace S3::Storage
{
    void StoreMatchingItems()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return;
        }

        auto containers = Home::GetContainers(player->GetParentCell());
        std::erase_if(containers, [](const auto* a_ref) { return ContainerList::IsUnlinked(a_ref->GetFormID()); });
        logger::info("Power used in cell {:08X}: {} containers",
                     player->GetParentCell() ? player->GetParentCell()->GetFormID() : 0, containers.size());
        if (containers.empty()) {
            const bool home = Home::IsPlayerHome(player->GetParentCell());
            RE::SendHUDMessage::ShowHUDMessage(home ? "There are no containers here" : "You are not in your home");
            return;
        }

        struct Target
        {
            RE::TESObjectREFR* container;
            std::int32_t       count;
        };
        std::unordered_map<RE::TESBoundObject*, Target> targets;
        for (auto* container : containers) {
            for (const auto& [object, count] : container->GetInventoryCounts(IsStorable)) {
                if (count <= 0) {
                    continue;
                }
                const auto [it, added] = targets.try_emplace(object, container, count);
                if (!added && count > it->second.count) {
                    it->second = { container, count };
                }
            }
        }

        std::int32_t             total = 0;
        std::vector<std::string> lines;
        const auto   inventory = player->GetInventory(IsStorable);
        for (const auto& [object, data] : inventory) {
            const auto& [count, entry] = data;
            const auto target = targets.find(object);
            if (count <= 0 || target == targets.end() || entry->IsFavorited() || entry->IsQuestObject()) {
                continue;
            }
            if (entry->IsWorn() && !object->IsWeapon() && !object->IsArmor()) {
                continue;
            }
            if (const auto moved = MoveItem(player, object, count, *entry, target->second.container); moved > 0) {
                logger::info("Stored {} x '{}' in {:08X} '{}'", moved, object->GetName(),
                             target->second.container->GetFormID(), target->second.container->GetDisplayFullName());
                total += moved;
                lines.push_back(std::format("Moved {} {} to {} in {}", moved, object->GetName(),
                                            target->second.container->GetDisplayFullName(),
                                            Home::CellName(target->second.container)));
            }
        }

        {
            std::scoped_lock guard(historyLock);
            history = std::move(lines);
        }

        const auto message = total == 0 ? "Nothing to store"s : std::format("Stored {} item{}", total, total == 1 ? "" : "s");
        RE::SendHUDMessage::ShowHUDMessage(message.c_str());
    }

    std::vector<std::string> GetHistory()
    {
        std::scoped_lock guard(historyLock);
        return history;
    }

    void ClearHistory()
    {
        std::scoped_lock guard(historyLock);
        history.clear();
    }
}
