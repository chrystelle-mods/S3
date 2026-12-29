#include "Home.h"

namespace
{
    constexpr RE::FormID kPlayerBase = 0x7;
    constexpr RE::FormID kPlayerFaction = 0xDB1;
    constexpr RE::FormID kLocTypePlayerHouse = 0xFC1A3;

    bool IsMerchantChest(const RE::TESObjectREFR* a_ref)
    {
        for (const auto* faction : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESFaction>()) {
            if (faction && faction->vendorData.merchantContainer == a_ref) {
                return true;
            }
        }
        return false;
    }

    RE::TESObjectCELL* CellOf(const RE::TESObjectREFR* a_ref)
    {
        auto* cell = a_ref->GetParentCell();
        return cell ? cell : a_ref->GetSaveParentCell();
    }
}

namespace S3::Home
{
    bool IsPlayerHome(RE::TESObjectCELL* a_cell)
    {
        if (!a_cell) {
            return false;
        }
        if (const auto* owner = a_cell->GetOwner();
            owner && (owner->GetFormID() == kPlayerBase || owner->GetFormID() == kPlayerFaction)) {
            return true;
        }
        const auto* location = a_cell->GetLocation();
        return location && location->HasKeywordID(kLocTypePlayerHouse);
    }

    bool IsInPlayerHome(const RE::TESObjectREFR* a_ref)
    {
        return a_ref && IsPlayerHome(CellOf(a_ref));
    }

    std::string CellName(const RE::TESObjectREFR* a_ref)
    {
        const auto* cell = a_ref ? CellOf(a_ref) : nullptr;
        if (!cell) {
            return "Unknown location";
        }
        if (const char* name = cell->GetFullName(); name && *name) {
            return name;
        }
        if (const auto* location = cell->GetLocation(); location && location->GetFullName() && *location->GetFullName()) {
            return location->GetFullName();
        }
        if (const auto* world = cell->GetRuntimeData().worldSpace; world && world->GetFullName() && *world->GetFullName()) {
            return world->GetFullName();
        }
        return std::format("Cell {:08X}", cell->GetFormID());
    }

    bool IsUsableContainer(RE::TESObjectREFR* a_ref)
    {
        if (!a_ref || a_ref->IsDeleted() || a_ref->IsDisabled()) {
            return false;
        }
        const auto* base = a_ref->GetBaseObject();
        return base && base->Is(RE::FormType::Container) &&
               a_ref->IsAnOwner(RE::PlayerCharacter::GetSingleton(), true, false) && !IsMerchantChest(a_ref);
    }

    bool IsStorageRef(const RE::TESObjectREFR* a_ref)
    {
        const auto* base = a_ref->GetBaseObject();
        return base && (base->Is(RE::FormType::Container) || base->Is(RE::FormType::Activator));
    }

    std::vector<RE::NiPointer<RE::TESObjectREFR>> GetStorageRefs(const RE::TESObjectCELL* a_cell)
    {
        // The callback runs under the cell's lock, so only collect there.
        std::vector<RE::NiPointer<RE::TESObjectREFR>> refs;
        a_cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
            if (IsStorageRef(a_ref)) {
                refs.emplace_back(a_ref);
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return refs;
    }

    std::vector<RE::TESObjectREFR*> ResolveContainers(const std::vector<RE::NiPointer<RE::TESObjectREFR>>& a_refs)
    {
        std::vector<RE::TESObjectREFR*> result;
        for (const auto& ref : a_refs) {
            const auto* base = ref->GetBaseObject();
            auto*       container = base && base->Is(RE::FormType::Activator) ? ref->GetLinkedRef(nullptr) : ref.get();
            if (container && std::ranges::find(result, container) == result.end() && IsUsableContainer(container)) {
                result.push_back(container);
            }
        }
        return result;
    }

    std::vector<RE::TESObjectREFR*> GetContainers(RE::TESObjectCELL* a_cell)
    {
        if (!a_cell) {
            return {};
        }
        auto       result = ResolveContainers(GetStorageRefs(a_cell));
        const bool home = IsPlayerHome(a_cell) || std::ranges::any_of(result, [&](const auto* a_container) {
            return CellOf(a_container) != a_cell && IsInPlayerHome(a_container);
        });
        if (!home) {
            result.clear();
        }
        return result;
    }
}
