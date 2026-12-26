#pragma once

// What counts as sunlight. The game has no mark for it, so this decides it in one place.
namespace Terrors::Sunlight
{
	/** @brief At kDataLoaded: finds the sun effects of Dawnguard and Dawnbreaker. */
	void Load();

	/** @brief One of the game's sun effects, one that carries their name or a sun keyword of another mod, or any harmful Restoration effect. */
	bool IsSun(const RE::EffectSetting* a_effect);
	/**
	 * @brief The sun damage of what hit somebody: magic, a weapon or an explosion that carries sunlight; 0 for anything else.
	 * @param a_wielder Whose hands to search for the weapon's own enchantment; may be null.
	 * @param a_target With one, the damage as it arrived, with every perk and resistance; without, what the record says.
	 */
	float GetDamage(const RE::TESForm* a_source, RE::Actor* a_wielder = nullptr, RE::Actor* a_target = nullptr);
	/** @brief Stendarr's Aura and its kind: sunlight around the actor that nobody can put out. */
	bool HasAura(RE::Actor& a_actor);
}
