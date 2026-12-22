#include "Power.h"

#include "Storage.h"

namespace
{
    RE::SpellItem* power = nullptr;

    class CastListener : public RE::BSTEventSink<RE::TESSpellCastEvent>
    {
    public:
        static CastListener* GetSingleton()
        {
            static CastListener singleton;
            return &singleton;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event,
                                              RE::BSTEventSource<RE::TESSpellCastEvent>*) override
        {
            if (a_event && a_event->spell == power->GetFormID() && a_event->object &&
                a_event->object->IsPlayerRef()) {
                SKSE::GetTaskInterface()->AddTask(S3::Storage::StoreMatchingItems);
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
}

namespace S3::Power
{
    void Register()
    {
        power = RE::TESDataHandler::GetSingleton()->LookupForm<RE::SpellItem>(0x801, "SkyrimSimpleStorage.esp");
        if (!power) {
            logger::error("SkyrimSimpleStorage.esp is not loaded, so the power is unavailable");
            return;
        }
        RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESSpellCastEvent>(CastListener::GetSingleton());
        logger::info("Power {:08X} registered", power->GetFormID());
    }

    void GiveToPlayer()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (power && player && !player->HasSpell(power)) {
            player->AddSpell(power);
            logger::info("Gave the power to the player");
        }
    }
}
