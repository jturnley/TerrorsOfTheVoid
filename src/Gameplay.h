#pragma once

#include "Visuals.h"

// Everything the creatures do beyond what their records say. Main thread only, driven once a frame.
namespace Terrors
{
	enum class Kind : std::uint8_t
	{
		kNone,
		kHusk,
		kMaiden,
		kMote
	};

	enum class Tier : std::uint8_t
	{
		kNone,
		kHusk,
		kShadow,
		kSpectre,
		kKing,
		kMaiden,
		kQueen,
		kMote,
		kElderMote
	};
}

namespace Terrors::Forms
{
	/** @brief At kDataLoaded: finds the records of TerrorsOfTheVoid.esp. False when the plugin is not active: nothing of ours runs then. */
	bool Load();
	bool IsLoaded();
	/** @brief A record of ours by its constant in FormIDs.h. */
	RE::TESForm* Get(RE::FormID a_localID);
	template <class T>
	T* Get(RE::FormID a_localID)
	{
		auto* form = Get(a_localID);
		return form ? form->As<T>() : nullptr;
	}

	/** @brief By race, never by skeleton or name. Safe on the thread that renders. */
	Kind GetKind(const RE::Actor& a_actor);
	Tier GetTier(const RE::Actor& a_actor);
}

namespace Terrors::Gameplay
{
	/** @brief After Forms::Load succeeded: event sinks and the frame hook. */
	void Install();
	/** @brief Loading another save, a new game: everything in flight is dropped. */
	void Reset();

	/** @brief Casts one of our damage or effect spells from a_caster on one target, so that resistances, difficulty and blame are the game's. */
	void Hit(RE::Actor* a_caster, RE::Actor& a_target, RE::SpellItem& a_spell, float a_magnitude = 0.0f);
	/** @brief The attacks, also used by the player's spells, staff and ring. */
	void StartSerpent(RE::Actor& a_caster, const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction, RE::SpellItem& a_spell);
	void StartEclipse(RE::Actor& a_caster);
	void StartSun(RE::Actor& a_caster, RE::Actor* a_target, float a_damage);
	/** @brief True when a torch, Candlelight or an aura of sunlight protects the actor from Gloom. */
	bool HasLight(RE::Actor& a_actor);
	/** @brief A creature that sunlight has touched: it gives nobody Gloom. */
	bool IsBurning(const RE::Actor& a_actor);
}

namespace Terrors::Items
{
	/** @brief Rings, loot, potions, lantern, veil, staff and the player's spells. */
	void Install();
	void Reset();
	/** @brief Once a frame from Gameplay, before it publishes: adds the ring's and lantern's part. */
	void Update(float a_frameTime, Visuals::Frame& a_frame);
	/** @brief One of our creatures died: loot, the rings' drop rule, the Mote's ember. Called once per death, and again for a Mote whose ember a load cut off. */
	void OnDeath(RE::Actor& a_actor, Tier a_tier, bool a_devoured);
}

namespace Terrors::Sounds
{
	/** @brief Swaps the sounds that animations name, for our races only. */
	void Install();
}
