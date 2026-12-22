#include "Config.h"
#include "ContainerList.h"
#include "Crafting.h"
#include "Power.h"
#include "UI.h"

namespace
{
    void InitializeLogging()
    {
        auto path = SKSE::log::log_directory();
        if (!path) {
            SKSE::stl::report_and_fail("SkyrimSimpleStorage: unable to find the SKSE logs directory."sv);
        }
        *path /= "SkyrimSimpleStorage.log";
        auto log = std::make_shared<spdlog::logger>(
            "Global", std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true));
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v");
    }

    void MessageHandler(SKSE::MessagingInterface::Message* a_msg)
    {
        switch (a_msg->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            S3::Power::Register();
            S3::ContainerList::Register();
            S3::Crafting::Register();
            S3::UI::Register();
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
            S3::ContainerList::KeepAllAvailable();
            S3::Power::GiveToPlayer();
            break;
        case SKSE::MessagingInterface::kNewGame:
            S3::Power::GiveToPlayer();
            break;
        default:
            break;
        }
    }
}

extern "C" DLLEXPORT constinit auto SKSEPlugin_Version = []() {
    SKSE::PluginVersionData v;
    v.PluginVersion(REL::Version("1.0.0.0"sv));
    v.PluginName("SkyrimSimpleStorage");
    v.UsesAddressLibrary();
    v.UsesNoStructs();
    return v;
}();

extern "C" DLLEXPORT bool SKSEPlugin_Query(const SKSE::QueryInterface*, SKSE::PluginInfo* a_info)
{
    a_info->infoVersion = SKSE::PluginInfo::kVersion;
    a_info->name = "SkyrimSimpleStorage";
    a_info->version = 1;
    return true;
}

extern "C" DLLEXPORT bool SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
    InitializeLogging();
    SKSE::Init(a_skse, false);
    S3::Config::Load();
    S3::ContainerList::RegisterSerialization();
    S3::Crafting::InstallHooks();
    logger::info("SkyrimSimpleStorage loaded");
    return SKSE::GetMessagingInterface()->RegisterListener(MessageHandler);
}
