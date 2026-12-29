#pragma once

namespace S3::Home
{
    bool IsPlayerHome(RE::TESObjectCELL* a_cell);
    bool IsInPlayerHome(const RE::TESObjectREFR* a_ref);

    // The name of the cell a_ref is in, or of its location or worldspace when the cell has none.
    std::string CellName(const RE::TESObjectREFR* a_ref);

    // Excludes disabled containers, merchant chests and containers owned by someone else.
    bool IsUsableContainer(RE::TESObjectREFR* a_ref);

    // Usable containers among a_refs, plus those that activators among a_refs link to in any cell.
    std::vector<RE::TESObjectREFR*> ResolveContainers(const std::vector<RE::NiPointer<RE::TESObjectREFR>>& a_refs);

    std::vector<RE::NiPointer<RE::TESObjectREFR>> GetStorageRefs(const RE::TESObjectCELL* a_cell);
    bool                                          IsStorageRef(const RE::TESObjectREFR* a_ref);

    // Containers usable from a_cell. Empty when a_cell is not part of a player home.
    std::vector<RE::TESObjectREFR*> GetContainers(RE::TESObjectCELL* a_cell);
}
