#pragma once

namespace Terrors
{
	inline constexpr float kMaxDarknessIntensity = 100.0f;
	inline constexpr float kMaxSmokeReach = 150.0f;
	inline constexpr float kMaxSmokeDensity = 1.0f;
	inline constexpr float kMaxEyeBrightness = 50.0f;
	inline constexpr float kMaxHuskDarkness = 10.0f;
	inline constexpr float kMaxNight = 8.0f;
	inline constexpr float kMinHuskSpread = 10.0f;
	inline constexpr float kMaxHuskSpread = 250.0f;

	struct Settings
	{
		bool  enabled = true;
		float darknessIntensity = 100.0f;  // Percent, for everything that dims its surroundings
		float nightOutside = 3.5f;  // Light a fight against Husks takes from the whole world, by day
		float nightInside = 3.0f;
		float huskDarkness = 4.0f;  // Light a Husk takes away along a look through its middle
		float huskSpread = 170.0f;  // How far that reaches from its skin
		float smokeReach = 40.0f;   // Maiden and Mote
		float smokeDensity = 0.12f;
		float eyeColor[3]{ 0.15f, 0.4f, 1.0f };  // Without an enchanted weapon; deeper than the pale blue of cold
		float eyeBrightness = 6.0f;
		bool  diagnostics = false;  // Only in the file: writes every attack and hit to the log

		static Settings Get();
		static void     Set(const Settings& a_settings);
		static void     Load();
		static void     Save();
		/** @brief While diagnosing: loads the file again when it has changed. */
		static void     LoadChanges();
		/** @brief Whether to write down what the creatures do. Fast enough to ask anywhere. */
		static bool     IsDiagnosing();
	};
}
