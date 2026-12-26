#include "Settings.h"

#include <nlohmann/json.hpp>

namespace Terrors
{
	namespace
	{
		constexpr auto kPath = "Data/SKSE/Plugins/TerrorsOfTheVoid.json";

		std::mutex settingsLock;
		Settings   current;

		std::atomic<bool> diagnosing = false;

		// Calls a_visit(name, member) for every setting, so that loading and saving cannot disagree.
		void VisitSettings(auto& a_settings, auto&& a_visit)
		{
			a_visit("Enabled", a_settings.enabled);
			a_visit("DarknessIntensity", a_settings.darknessIntensity);
			a_visit("NightOutside", a_settings.nightOutside);
			a_visit("NightInside", a_settings.nightInside);
			a_visit("HuskDarkness", a_settings.huskDarkness);
			a_visit("HuskSpread", a_settings.huskSpread);
			a_visit("SmokeReach", a_settings.smokeReach);
			a_visit("SmokeDensity", a_settings.smokeDensity);
			a_visit("EyeColorRed", a_settings.eyeColor[0]);
			a_visit("EyeColorGreen", a_settings.eyeColor[1]);
			a_visit("EyeColorBlue", a_settings.eyeColor[2]);
			a_visit("EyeBrightness", a_settings.eyeBrightness);
			a_visit("Diagnostics", a_settings.diagnostics);
		}

		void Sanitize(Settings& a_settings)
		{
			const Settings defaults;
			const auto     limit = [](float& a_value, float a_default, float a_min, float a_max) {
				a_value = std::clamp(std::isfinite(a_value) ? a_value : a_default, a_min, a_max);
			};
			limit(a_settings.darknessIntensity, defaults.darknessIntensity, 0.0f, kMaxDarknessIntensity);
			limit(a_settings.nightOutside, defaults.nightOutside, 0.0f, kMaxNight);
			limit(a_settings.nightInside, defaults.nightInside, 0.0f, kMaxNight);
			limit(a_settings.huskDarkness, defaults.huskDarkness, 0.0f, kMaxHuskDarkness);
			limit(a_settings.huskSpread, defaults.huskSpread, kMinHuskSpread, kMaxHuskSpread);
			limit(a_settings.smokeReach, defaults.smokeReach, 0.0f, kMaxSmokeReach);
			limit(a_settings.smokeDensity, defaults.smokeDensity, 0.0f, kMaxSmokeDensity);
			limit(a_settings.eyeColor[0], defaults.eyeColor[0], 0.0f, 1.0f);
			limit(a_settings.eyeColor[1], defaults.eyeColor[1], 0.0f, 1.0f);
			limit(a_settings.eyeColor[2], defaults.eyeColor[2], 0.0f, 1.0f);
			limit(a_settings.eyeBrightness, defaults.eyeBrightness, 0.0f, kMaxEyeBrightness);
		}
	}

	Settings Settings::Get()
	{
		const std::scoped_lock lock(settingsLock);
		return current;
	}

	void Settings::Set(const Settings& a_settings)
	{
		Settings checked = a_settings;
		Sanitize(checked);
		const std::scoped_lock lock(settingsLock);
		current = checked;
		diagnosing = checked.diagnostics;
	}

	bool Settings::IsDiagnosing()
	{
		return diagnosing.load(std::memory_order_relaxed);
	}

	void Settings::Load()
	{
		Settings      loaded;
		std::ifstream file(kPath);
		if (!file) {
			logger::info("No {}, using the default settings", kPath);
			return;
		}
		const auto data = nlohmann::json::parse(file, nullptr, false);
		if (!data.is_object()) {
			logger::error("{} is damaged, using the default settings", kPath);
			return;
		}
		VisitSettings(loaded, [&]<class T>(const char* a_name, T& a_value) {
			const auto found = data.find(a_name);
			if (found == data.end())
				return;
			if constexpr (std::is_same_v<T, bool>) {
				if (found->is_boolean())
					a_value = found->template get<bool>();
			} else if (found->is_number()) {
				a_value = found->template get<float>();
			}
		});
		Set(loaded);
	}

	void Settings::LoadChanges()
	{
		static std::filesystem::file_time_type known{};
		std::error_code                        error;
		const auto                             written = std::filesystem::last_write_time(kPath, error);
		if (error || written == known)
			return;
		if (std::exchange(known, written) != std::filesystem::file_time_type{})
			Load();
	}

	void Settings::Save()
	{
		auto                   settings = Get();
		nlohmann::ordered_json data;
		VisitSettings(settings, [&](const char* a_name, const auto& a_value) { data[a_name] = a_value; });
		std::ofstream file(kPath, std::ios::trunc);
		file << data.dump(1, '\t') << '\n';
		file.flush();
		if (!file)
			logger::error("Could not save {}", kPath);
	}
}
