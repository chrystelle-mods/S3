#include "Crafting.h"

#include <MinHook.h>

#include "Config.h"
#include "ContainerList.h"
#include "Home.h"

namespace
{
    // One line the alchemy or enchanting list gets from the containers.
    struct ExtraEntry
    {
        RE::TESBoundObject* object;
        std::int32_t        count;
        RE::ExtraDataList*  soul;  // set for a soul gem filled by the player
        bool                merged{ false };
    };

    std::recursive_mutex                                  lock;
    std::atomic_bool                                      dirty{ true };
    RE::ObjectRefHandle                                   station;
    std::vector<RE::ObjectRefHandle>                      sources;
    std::unordered_map<RE::TESBoundObject*, std::int32_t> stored;
    std::vector<ExtraEntry>                               extras;
    std::int32_t                                          playerEntries = 0;

    bool IsMaterial(RE::TESBoundObject& a_object)
    {
        return !a_object.IsWeapon() && !a_object.IsArmor();
    }

    RE::NiPointer<RE::TESObjectREFR> GetStation()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto  ref = player ? player->GetOccupiedFurniture().get() : nullptr;
        auto* base = ref ? ref->GetBaseObject() : nullptr;
        auto* furniture = base ? base->As<RE::TESFurniture>() : nullptr;
        using BenchType = RE::TESFurniture::WorkBenchData::BenchType;
        return furniture && furniture->workBenchData.benchType.get() != BenchType::kNone ? ref : nullptr;
    }

    std::vector<RE::TESObjectREFR*> FindSources(RE::TESObjectREFR* a_station)
    {
        std::vector<RE::TESObjectREFR*> result;
        switch (S3::Config::source.load()) {
        case S3::Config::Source::kAnywhere:
            for (const auto id : S3::ContainerList::GetAll()) {
                if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id); S3::Home::IsUsableContainer(ref)) {
                    result.push_back(ref);
                }
            }
            return result;
        case S3::Config::Source::kSameCell:
            if (const auto* cell = a_station->GetParentCell()) {
                result = S3::Home::ResolveContainers(S3::Home::GetStorageRefs(cell));
            }
            break;
        case S3::Config::Source::kDistance:
            {
                std::vector<RE::NiPointer<RE::TESObjectREFR>> refs;
                RE::TES::GetSingleton()->ForEachReferenceInRange(
                    a_station, static_cast<float>(S3::Config::distance.load()), [&](RE::TESObjectREFR* a_ref) {
                        if (a_ref && S3::Home::IsStorageRef(a_ref)) {
                            refs.emplace_back(a_ref);
                        }
                        return RE::BSContainer::ForEachResult::kContinue;
                    });
                result = S3::Home::ResolveContainers(refs);
            }
            break;
        case S3::Config::Source::kNever:
            break;
        }
        std::erase_if(result, [](const auto* a_ref) { return !S3::ContainerList::Contains(a_ref->GetFormID()); });
        return result;
    }

    void AddContents(RE::TESObjectREFR* a_container)
    {
        for (const auto& [object, data] : a_container->GetInventory(IsMaterial)) {
            const auto& [count, entry] = data;
            if (count <= 0 || entry->IsQuestObject()) {
                continue;
            }
            stored[object] += count;

            const bool soulGem = object->IsSoulGem();
            if (!soulGem && !object->Is(RE::FormType::Ingredient)) {
                continue;
            }
            auto plain = count;
            if (soulGem && entry->extraLists) {
                for (auto* extra : *entry->extraLists) {
                    if (extra && extra->HasType(RE::ExtraDataType::kSoul)) {
                        extras.push_back({ object, extra->GetCount(), extra });
                        plain -= extra->GetCount();
                    }
                }
            }
            if (plain > 0) {
                const auto existing = std::ranges::find_if(
                    extras, [&](const ExtraEntry& a_entry) { return a_entry.object == object && !a_entry.soul; });
                if (existing != extras.end()) {
                    existing->count += plain;
                } else {
                    extras.push_back({ object, plain, nullptr });
                }
            }
        }
    }

    // Requires the lock. False when the player is not at a crafting station.
    bool Refresh()
    {
        const auto current = GetStation();
        if (!current) {
            return false;
        }
        const auto handle = current->CreateRefHandle();
        if (dirty.exchange(false) || handle != station) {
            station = handle;
            sources.clear();
            stored.clear();
            extras.clear();
            for (auto* container : FindSources(current.get())) {
                sources.push_back(container->CreateRefHandle());
                AddContents(container);
            }
            logger::info("Station {:08X}: using {} of {} listed containers", current->GetFormID(), sources.size(),
                         S3::ContainerList::GetAll().size());
        }
        return true;
    }

    struct EntryCount
    {
        static std::int32_t thunk(RE::TESObjectREFR* a_ref, bool a_merchant, bool a_playable)
        {
            const auto count = func(a_ref, a_merchant, a_playable);
            if (!a_ref->IsPlayerRef() || a_merchant || count < 0) {
                return count;
            }
            std::scoped_lock guard(lock);
            if (!Refresh()) {
                return count;
            }
            playerEntries = count;
            for (auto& extra : extras) {
                extra.merged = false;
            }
            return count + static_cast<std::int32_t>(extras.size());
        }
        static inline decltype(&thunk) func;
    };

    // The caller owns and frees the returned entry, and skips null ones.
    struct EntryAt
    {
        static RE::InventoryEntryData* thunk(RE::TESObjectREFR* a_ref, std::int32_t a_index, bool a_merchant)
        {
            if (!a_ref->IsPlayerRef() || a_merchant) {
                return func(a_ref, a_index, a_merchant);
            }
            std::scoped_lock guard(lock);
            if (extras.empty() || !GetStation()) {
                return func(a_ref, a_index, a_merchant);
            }

            if (a_index < playerEntries) {
                auto* entry = func(a_ref, a_index, a_merchant);
                if (entry && entry->object && !entry->IsQuestObject() &&
                    entry->GetSoulLevel() == BaseSoul(entry->object)) {
                    for (auto& extra : extras) {
                        if (extra.object == entry->object && !extra.soul && !extra.merged) {
                            entry->countDelta += extra.count;
                            extra.merged = true;
                            break;
                        }
                    }
                }
                return entry;
            }

            const auto index = static_cast<std::size_t>(a_index - playerEntries);
            if (index >= extras.size() || extras[index].merged) {
                return nullptr;
            }
            const auto& extra = extras[index];
            auto*       entry = new RE::InventoryEntryData(extra.object, extra.count);
            if (extra.soul) {
                entry->AddExtraList(extra.soul);
            }
            return entry;
        }
        static inline decltype(&thunk) func;

        static RE::SOUL_LEVEL BaseSoul(const RE::TESBoundObject* a_object)
        {
            const auto* gem = a_object->As<RE::TESSoulGem>();
            return gem ? gem->GetContainedSoul() : RE::SOUL_LEVEL::kNone;
        }
    };

    struct ItemCount
    {
        static std::int32_t thunk(RE::InventoryChanges* a_inventory, RE::TESBoundObject* a_item, void* a_filter)
        {
            const auto count = func(a_inventory, a_item, a_filter);
            if (!a_inventory->owner || !a_inventory->owner->IsPlayerRef()) {
                return count;
            }
            std::scoped_lock guard(lock);
            if (!Refresh()) {
                return count;
            }
            const auto it = stored.find(a_item);
            return it != stored.end() ? count + it->second : count;
        }
        static inline decltype(&thunk) func;
    };

    struct RemoveItem
    {
        static RE::ObjectRefHandle* thunk(RE::PlayerCharacter* a_player, RE::ObjectRefHandle* a_result,
                                          RE::TESBoundObject* a_item, std::int32_t a_count,
                                          RE::ITEM_REMOVE_REASON a_reason, RE::ExtraDataList* a_extra,
                                          RE::TESObjectREFR* a_moveTo, const RE::NiPoint3* a_dropLoc,
                                          const RE::NiPoint3* a_rotate)
        {
            const auto original = [&](std::int32_t a_number) {
                return func(a_player, a_result, a_item, a_number, a_reason, a_extra, a_moveTo, a_dropLoc, a_rotate);
            };

            if (a_reason != RE::ITEM_REMOVE_REASON::kRemove || a_moveTo || !a_item || a_count <= 0 ||
                !IsMaterial(*a_item) || !RE::UI::GetSingleton()->IsMenuOpen(RE::CraftingMenu::MENU_NAME)) {
                return original(a_count);
            }

            // Removing items runs game code that can come back to these hooks, so work on a copy.
            std::vector<RE::ObjectRefHandle> containers;
            {
                std::scoped_lock guard(lock);
                if (Refresh() && stored.contains(a_item)) {
                    containers = sources;
                }
            }
            if (containers.empty()) {
                return original(a_count);
            }

            const auto isItem = [&](RE::TESBoundObject& a_object) { return &a_object == a_item; };

            if (a_extra) {
                for (const auto& handle : containers) {
                    const auto container = handle.get();
                    if (container && Holds(container->GetInventory(isItem), a_extra)) {
                        Log(a_item, a_count, container.get());
                        std::construct_at(a_result,
                                          container->RemoveItem(a_item, a_count, a_reason, a_extra, nullptr));
                        S3::Crafting::Invalidate();
                        return a_result;
                    }
                }
            }

            const auto carried = std::max(CountOf(a_player, isItem), 0);
            if (carried >= a_count) {
                return original(a_count);
            }

            if (carried > 0) {
                original(carried);
            } else {
                std::construct_at(a_result);
            }
            auto missing = a_count - carried;
            for (const auto& handle : containers) {
                const auto container = handle.get();
                const auto taken = container ? std::min(CountOf(container.get(), isItem), missing) : 0;
                if (taken > 0) {
                    container->RemoveItem(a_item, taken, a_reason, nullptr, nullptr);
                    Log(a_item, taken, container.get());
                    missing -= taken;
                }
                if (missing <= 0) {
                    break;
                }
            }
            S3::Crafting::Invalidate();
            if (missing > 0) {
                logger::warn("{} x '{}' could not be found to remove", missing, a_item->GetName());
            }
            return a_result;
        }
        static inline REL::Relocation<decltype(thunk)> func;

    private:
        static std::int32_t CountOf(RE::TESObjectREFR* a_ref, const std::function<bool(RE::TESBoundObject&)>& a_filter)
        {
            const auto counts = a_ref->GetInventoryCounts(a_filter);
            return counts.empty() ? 0 : counts.begin()->second;
        }

        static bool Holds(const RE::TESObjectREFR::InventoryItemMap& a_items, const RE::ExtraDataList* a_extra)
        {
            for (const auto& data : a_items | std::views::values) {
                if (data.second->extraLists) {
                    for (const auto* extra : *data.second->extraLists) {
                        if (extra == a_extra) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        static void Log(const RE::TESBoundObject* a_item, std::int32_t a_count, const RE::TESObjectREFR* a_container)
        {
            logger::info("Used {} x '{}' from {:08X}", a_count, a_item->GetName(), a_container->GetFormID());
        }
    };

    template <class Hook>
    bool Detour(REL::RelocationID a_id)
    {
        auto* target = reinterpret_cast<void*>(a_id.address());
        return MH_CreateHook(target, reinterpret_cast<void*>(&Hook::thunk), reinterpret_cast<void**>(&Hook::func)) ==
                   MH_OK &&
               MH_EnableHook(target) == MH_OK;
    }

    class MenuListener : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
    public:
        static MenuListener* GetSingleton()
        {
            static MenuListener singleton;
            return &singleton;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
                                              RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (a_event && !a_event->opening && a_event->menuName == RE::CraftingMenu::MENU_NAME) {
                S3::Crafting::Invalidate();
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
}

namespace S3::Crafting
{
    void InstallHooks()
    {
        MH_Initialize();
        const bool entryCount = Detour<EntryCount>(RELOCATION_ID(19274, 19700));
        const bool entryAt = Detour<EntryAt>(RELOCATION_ID(19273, 19699));
        const bool itemCount = Detour<ItemCount>(RELOCATION_ID(15869, 16109));
        RemoveItem::func = REL::Relocation<std::uintptr_t>(RE::VTABLE_PlayerCharacter[0]).write_vfunc(0x56, RemoveItem::thunk);
        logger::info("Crafting hooks: entry count {}, entry {}, item count {}", entryCount, entryAt, itemCount);
    }

    void Register()
    {
        RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(MenuListener::GetSingleton());
    }

    void Invalidate()
    {
        dirty = true;
    }
}
