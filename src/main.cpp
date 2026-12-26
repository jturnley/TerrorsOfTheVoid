#include "Creatures.h"
#include "Gameplay.h"
#include "Localization.h"
#include "Menu.h"
#include "Settings.h"
#include "Sunlight.h"
#include "Visuals.h"

namespace
{
	void InitializeLog()
	{
		try {
			auto path = logger::log_directory();
			if (!path)
				return;
			*path /= "TerrorsOfTheVoid.log";
			auto log = std::make_shared<spdlog::logger>("global", std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true));
			log->set_level(spdlog::level::info);
			log->flush_on(spdlog::level::info);
			log->set_pattern("[%H:%M:%S.%e] [%l] %v");
			spdlog::set_default_logger(std::move(log));
		} catch (const std::exception&) {
			// A locked file, or a folder name outside the system's code page: the plugin works without a log.
		}
	}

	void OnDataLoaded()
	{
		using namespace Terrors;
		L10n::Load();  // The game has read its language only by now
		const bool hasForms = Forms::Load();
		Sunlight::Load();
		Menu::Register();
		if (!hasForms) {
			logger::error("TerrorsOfTheVoid.esp is not active; nothing of this mod runs");
			return;
		}
		Gameplay::Install();
		Items::Install();
		Sounds::Install();
		// Dark Light opens its interface in this same message, perhaps after this plugin's turn.
		SKSE::GetTaskInterface()->AddTask([] {
			if (Creatures::Connect())
				logger::info("Ready");
		});
	}

	/** @brief Another game begins: nothing of the last one may reach into it. */
	void Reset()
	{
		using namespace Terrors;
		if (Forms::IsLoaded()) {
			Gameplay::Reset();
			Items::Reset();
		}
		Visuals::Clear();
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		using namespace Terrors;
		switch (a_message->type) {
		case SKSE::MessagingInterface::kPostPostLoad:
			Settings::Load();
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			OnDataLoaded();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			Reset();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	InitializeLog();
	SKSE::Init(a_skse, { .log = false });
	const auto* plugin = SKSE::PluginDeclaration::GetSingleton();
	logger::info("{} {} on Skyrim {}", plugin->GetName(), plugin->GetVersion().string("."sv), REL::Module::get().version().string("."sv));
	return SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
}
