#include "ContainerList.h"

#include "Crafting.h"
#include "Home.h"
#include "Storage.h"

namespace
{
    constexpr std::uint32_t kPluginID = 'S3ST';
    constexpr std::uint32_t kRecordList = 'LIST';
    constexpr std::uint32_t kRecordUnlinked = 'UNLK';
    constexpr std::uint32_t kVersion = 1;
    constexpr std::uint32_t kMaxSaved = 0x10000;
    constexpr RE::FormID    kPlayerRef = 0x14;

    std::mutex           lock;
    std::set<RE::FormID> containers;
    std::set<RE::FormID> unlinked;

    struct Names
    {
        std::string name;
        std::string cell;
    };
    std::map<RE::FormID, Names> names;

    // Game thread only. The menu reads the copies.
    void RememberNames(RE::TESObjectREFR* a_container)
    {
        Names entry{ a_container->GetDisplayFullName(), S3::Home::CellName(a_container) };
        std::scoped_lock guard(lock);
        names[a_container->GetFormID()] = std::move(entry);
    }

    std::vector<S3::ContainerList::Entry> MakeEntries(const std::set<RE::FormID>& a_ids)
    {
        std::vector<S3::ContainerList::Entry> result;
        for (const auto id : a_ids) {
            const auto found = names.find(id);
            if (found == names.end()) {
                result.push_back({ id, std::format("Container {:08X}", id), "Unknown location" });
            } else {
                result.push_back({ id, found->second.name, found->second.cell });
            }
        }
        return result;
    }

    // Without this the game drops an ordinary chest when its cell unloads. The persistent flag alone is not enough
    // to skip it: a script can hold a reference for a moment and then let it go.
    void KeepAvailable(RE::TESObjectREFR* a_container)
    {
        RE::TESForm* owner = RE::PlayerCharacter::GetSingleton()->GetBaseObject();
        const auto*  promoted = a_container->extraList.GetByType<RE::ExtraPromotedRef>();
        if (promoted && std::ranges::find(promoted->promotedRefOwners, owner) != promoted->promotedRefOwners.end()) {
            return;
        }
        const bool done = RE::BGSDynamicPersistenceManager::GetSingleton()->PromoteReference(a_container, owner);
        logger::info("Made container {:08X} persistent: {}", a_container->GetFormID(), done);
    }

    void TryAdd(RE::FormID a_id)
    {
        if (S3::ContainerList::Contains(a_id) || S3::ContainerList::IsUnlinked(a_id)) {
            return;
        }
        auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_id);
        if (!ref || !S3::Home::IsUsableContainer(ref)) {
            return;
        }
        if (!S3::Home::IsInPlayerHome(ref)) {
            const auto here = S3::Home::GetContainers(RE::PlayerCharacter::GetSingleton()->GetParentCell());
            if (std::ranges::find(here, ref) == here.end()) {
                return;
            }
        }
        KeepAvailable(ref);
        RememberNames(ref);
        {
            std::scoped_lock guard(lock);
            containers.insert(a_id);
        }
        S3::Crafting::Invalidate();
        logger::info("Added container {:08X} '{}' to the list", a_id, ref->GetDisplayFullName());
    }

    class ContainerListener : public RE::BSTEventSink<RE::TESContainerChangedEvent>
    {
    public:
        static ContainerListener* GetSingleton()
        {
            static ContainerListener singleton;
            return &singleton;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event,
                                              RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
        {
            if (!a_event) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (S3::ContainerList::Contains(a_event->oldContainer) ||
                S3::ContainerList::Contains(a_event->newContainer)) {
                S3::Crafting::Invalidate();
            } else if (a_event->oldContainer == kPlayerRef && a_event->newContainer != 0) {
                SKSE::GetTaskInterface()->AddTask([id = a_event->newContainer]() { TryAdd(id); });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    void SaveRecord(SKSE::SerializationInterface* a_interface, std::uint32_t a_type, const std::set<RE::FormID>& a_ids)
    {
        if (!a_interface->OpenRecord(a_type, kVersion)) {
            logger::error("Could not save container record {:08X}", a_type);
            return;
        }
        a_interface->WriteRecordData(static_cast<std::uint32_t>(a_ids.size()));
        for (const auto id : a_ids) {
            a_interface->WriteRecordData(id);
        }
    }

    void OnSave(SKSE::SerializationInterface* a_interface)
    {
        std::scoped_lock guard(lock);
        SaveRecord(a_interface, kRecordList, containers);
        SaveRecord(a_interface, kRecordUnlinked, unlinked);
    }

    void OnRevert(SKSE::SerializationInterface*)
    {
        {
            std::scoped_lock guard(lock);
            containers.clear();
            unlinked.clear();
            names.clear();
        }
        S3::Storage::ClearHistory();
        S3::Crafting::Invalidate();
    }

    void OnLoad(SKSE::SerializationInterface* a_interface)
    {
        std::set<RE::FormID> loaded;
        std::set<RE::FormID> loadedUnlinked;
        std::uint32_t        type = 0;
        std::uint32_t        version = 0;
        std::uint32_t        length = 0;
        while (a_interface->GetNextRecordInfo(type, version, length)) {
            std::uint32_t count = 0;
            auto* target = type == kRecordList ? &loaded : type == kRecordUnlinked ? &loadedUnlinked : nullptr;
            if (!target || version != kVersion ||
                a_interface->ReadRecordData(count) != sizeof(count) || count > kMaxSaved) {
                logger::warn("Skipped an unreadable container list record");
                continue;
            }
            for (std::uint32_t i = 0; i < count; ++i) {
                RE::FormID id = 0;
                if (a_interface->ReadRecordData(id) != sizeof(id)) {
                    logger::warn("The saved container list ended early");
                    break;
                }
                if (a_interface->ResolveFormID(id, id)) {
                    target->insert(id);
                }
            }
        }
        for (const auto id : loadedUnlinked) {
            loaded.erase(id);
        }
        logger::info("Loaded {} containers, {} unlinked", loaded.size(), loadedUnlinked.size());
        {
            std::scoped_lock guard(lock);
            containers = std::move(loaded);
            unlinked = std::move(loadedUnlinked);
        }
        S3::Crafting::Invalidate();
    }
}

namespace S3::ContainerList
{
    void Register()
    {
        RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESContainerChangedEvent>(
            ContainerListener::GetSingleton());
    }

    void RegisterSerialization()
    {
        auto* serialization = SKSE::GetSerializationInterface();
        serialization->SetUniqueID(kPluginID);
        serialization->SetSaveCallback(OnSave);
        serialization->SetLoadCallback(OnLoad);
        serialization->SetRevertCallback(OnRevert);
    }

    void KeepAllAvailable()
    {
        const auto  ids = GetAll();
        std::size_t missing = 0;
        for (const auto id : ids) {
            if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
                KeepAvailable(ref);
                RememberNames(ref);
            } else {
                ++missing;
                logger::warn("Container {:08X} is on the list but not available", id);
            }
        }
        logger::info("{} of {} listed containers are available", ids.size() - missing, ids.size());

        std::vector<RE::FormID> off;
        {
            std::scoped_lock guard(lock);
            off.assign(unlinked.begin(), unlinked.end());
        }
        for (const auto id : off) {
            if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
                RememberNames(ref);
            }
        }
    }

    std::vector<RE::FormID> GetAll()
    {
        std::scoped_lock guard(lock);
        return { containers.begin(), containers.end() };
    }

    bool Contains(RE::FormID a_id)
    {
        std::scoped_lock guard(lock);
        return containers.contains(a_id);
    }

    bool IsUnlinked(RE::FormID a_id)
    {
        std::scoped_lock guard(lock);
        return unlinked.contains(a_id);
    }

    std::vector<Entry> GetLinked()
    {
        std::scoped_lock guard(lock);
        return MakeEntries(containers);
    }

    std::vector<Entry> GetUnlinked()
    {
        std::scoped_lock guard(lock);
        return MakeEntries(unlinked);
    }

    void Unlink(RE::FormID a_id)
    {
        {
            std::scoped_lock guard(lock);
            if (!containers.erase(a_id)) {
                return;
            }
            unlinked.insert(a_id);
        }
        S3::Crafting::Invalidate();
        logger::info("Unlinked container {:08X}", a_id);
    }

    void Link(RE::FormID a_id)
    {
        {
            std::scoped_lock guard(lock);
            if (!unlinked.erase(a_id)) {
                return;
            }
            containers.insert(a_id);
        }
        S3::Crafting::Invalidate();
        logger::info("Linked container {:08X}", a_id);
    }
}
