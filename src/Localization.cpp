#include "Localization.h"

namespace Terrors::L10n
{
	namespace
	{
		std::unordered_map<std::string, std::string> table;
		std::unordered_map<std::string, std::string> labels;
		std::mutex                                   labelLock;

		std::string GetGameLanguage()
		{
			auto*       settings = RE::INISettingCollection::GetSingleton();
			auto*       setting = settings ? settings->GetSetting("sLanguage:General") : nullptr;
			const char* text = setting && setting->GetType() == RE::Setting::Type::kString ? setting->GetString() : nullptr;
			std::string language = text ? text : "";
			std::ranges::transform(language, language.begin(), [](unsigned char a_char) { return static_cast<char>(std::toupper(a_char)); });
			return language.empty() ? "ENGLISH" : language;
		}
	}

	void Load()
	{
		const auto    language = GetGameLanguage();
		const auto    path = std::filesystem::path("Data/SKSE/Plugins/TerrorsOfTheVoid/Translations") / ("TerrorsOfTheVoid_" + language + ".txt");
		std::ifstream file(path, std::ios::binary);
		if (!file) {
			logger::info("Language {}: no translation, using English", language);
			return;
		}
		std::string line;
		while (std::getline(file, line)) {
			if (line.starts_with("\xEF\xBB\xBF"))
				line.erase(0, 3);
			if (line.ends_with('\r'))
				line.pop_back();
			const auto tab = line.find('\t');
			if (line.starts_with('#') || tab == std::string::npos || tab == 0 || tab + 1 == line.size())
				continue;
			table[line.substr(0, tab)] = line.substr(tab + 1);
		}
		logger::info("Language {}: {} texts", language, table.size());
	}

	const char* T(const char* a_key, const char* a_english)
	{
		// The table only changes in Load, before anything asks for a text.
		const auto found = table.find(a_key);
		return found != table.end() ? found->second.c_str() : a_english;
	}

	const char* L(const char* a_key, const char* a_english)
	{
		const std::scoped_lock lock(labelLock);
		auto&                  label = labels[a_key];
		if (label.empty())
			label = std::string(T(a_key, a_english)) + "##" + a_key;
		return label.c_str();
	}
}
