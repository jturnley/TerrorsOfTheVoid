#include "Menu.h"

#include "Creatures.h"
#include "Gameplay.h"
#include "Localization.h"
#include "Settings.h"

#include "SKSEMenuFramework.h"

namespace Terrors::Menu
{
	namespace
	{
		namespace UI = ImGuiMCP;
		using L10n::L;
		using L10n::T;

		void Hint(const char* a_text)
		{
			if (UI::IsItemHovered() && UI::BeginTooltip()) {
				constexpr float kWrapWidth = 480.0f;
				UI::PushTextWrapPos(kWrapWidth);
				UI::TextUnformatted(a_text);
				UI::PopTextWrapPos();
				UI::EndTooltip();
			}
		}

		// Edits a copy and saves once a slider is let go.
		void EditSettings(bool (*a_draw)(Settings&))
		{
			static bool unsaved = false;
			auto        settings = Settings::Get();
			if (a_draw(settings)) {
				Settings::Set(settings);
				unsaved = true;
			}
			if (unsaved && !UI::IsAnyItemActive()) {
				Settings::Save();
				unsaved = false;
			}
		}

		void DrawStatus()
		{
			if (!Forms::IsLoaded()) {
				UI::TextWrapped("%s", T("status_no_plugin", "TerrorsOfTheVoid.esp is not active, so there are no creatures of the Void."));
				UI::Separator();
				return;
			}
			if (!Creatures::IsConnected()) {
				UI::TextWrapped("%s", T("status_no_dark_light", "Dark Light is missing, too old or off, so the creatures keep their plain black models. TerrorsOfTheVoid.log and DarkLight.log say why."));
				UI::Separator();
				return;
			}
			if (Settings::Get().enabled && !Creatures::IsDrawing())
				UI::TextWrapped("%s", T("status_not_drawing", "Dark Light is not drawing now. Its own menu page says why."));
			const auto creatures = Creatures::GetDrawn();
			UI::Text(T("status", "Creatures drawn as darkness now: %u"), static_cast<unsigned>(creatures.size()));
			for (const auto& creature : creatures) {
				UI::Bullet();
				UI::Text(T("status_level", "%s, level %u"), creature.name.c_str(), static_cast<unsigned>(creature.level));
			}
			UI::Separator();
		}

		bool DrawCreatureSettings(Settings& settings)
		{
			bool changed = false;
			changed |= UI::Checkbox(L("enabled", "Enabled"), &settings.enabled);
			Hint(T("enabled_tooltip", "Turns off only what Dark Light draws. The creatures and their attacks stay in the game."));
			changed |= UI::SliderFloat(L("darkness_intensity", "Darkness Intensity"), &settings.darknessIntensity, 0.0f, kMaxDarknessIntensity, "%.0f%%", UI::ImGuiSliderFlags_AlwaysClamp);
			Hint(T("darkness_intensity_tooltip", "How much the creatures, their attacks and the two rings dim their surroundings. It also scales the night of a fight against Husks; at 0% there is none."));
			changed |= UI::SliderFloat(L("night_outside", "Night Outside"), &settings.nightOutside, 0.0f, kMaxNight, "%.1f", UI::ImGuiSliderFlags_AlwaysClamp);
			Hint(T("night_tooltip", "How dark the whole world turns while Husks fight you. A torch or Candlelight holds the night off close to you. 0 turns it off."));
			changed |= UI::SliderFloat(L("night_inside", "Night Inside"), &settings.nightInside, 0.0f, kMaxNight, "%.1f", UI::ImGuiSliderFlags_AlwaysClamp);
			Hint(T("night_tooltip", "How dark the whole world turns while Husks fight you. A torch or Candlelight holds the night off close to you. 0 turns it off."));
			changed |= UI::SliderFloat(L("husk_darkness", "Husk Darkness"), &settings.huskDarkness, 0.0f, kMaxHuskDarkness, "%.1f", UI::ImGuiSliderFlags_AlwaysClamp);
			Hint(T("husk_darkness_tooltip", "How much light a Husk takes away. Low values leave only a dimness around the eyes, high ones a black figure."));
			changed |= UI::SliderFloat(L("husk_spread", "Husk Spread"), &settings.huskSpread, kMinHuskSpread, kMaxHuskSpread, "%.0f", UI::ImGuiSliderFlags_AlwaysClamp);
			Hint(T("husk_spread_tooltip", "How far a Husk's darkness spreads from where its body would be, in game units."));
			changed |= UI::SliderFloat(L("smoke_reach", "Smoke Reach"), &settings.smokeReach, 0.0f, kMaxSmokeReach, "%.0f", UI::ImGuiSliderFlags_AlwaysClamp);
			Hint(T("smoke_reach_tooltip", "How far the smoke streams from the skin of Maidens and Motes, in game units. Husks have settings of their own."));
			changed |= UI::SliderFloat(L("smoke_density", "Smoke Density"), &settings.smokeDensity, 0.0f, kMaxSmokeDensity, "%.2f", UI::ImGuiSliderFlags_AlwaysClamp);
			changed |= UI::ColorEdit3(L("eye_color", "Eye Color"), settings.eyeColor);
			Hint(T("eye_color_tooltip", "Husks with a cold weapon always have pale blue eyes, those with a poisoned one sickly green eyes."));
			changed |= UI::SliderFloat(L("eye_brightness", "Eye Brightness"), &settings.eyeBrightness, 0.0f, kMaxEyeBrightness, "%.1f", UI::ImGuiSliderFlags_AlwaysClamp);
			UI::Separator();
			if (UI::Button(L("reset", "Restore Defaults"))) {
				settings = {};
				changed = true;
			}
			return changed;
		}

		void __stdcall DrawCreatures()
		{
			DrawStatus();
			EditSettings(DrawCreatureSettings);
		}
	}

	void Register()
	{
		if (!SKSEMenuFramework::IsInstalled() || !GetMenuFrameworkModule()) {
			logger::info("SKSE Menu Framework is not installed; settings can be changed in Data/SKSE/Plugins/TerrorsOfTheVoid.json");
			return;
		}
		SKSEMenuFramework::SetSection(T("name", "Terrors of the Void"));
		SKSEMenuFramework::AddSectionItem(T("section_creatures", "Creatures"), DrawCreatures);
	}
}
