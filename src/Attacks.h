#pragma once

#include "Attacks.Rules.h"
#include "Gameplay.h"
#include "Settings.h"

#include <functional>

// What the creatures have sent into the world and how it moves, hits and looks. Used by Gameplay.cpp, on the main thread only.
namespace Terrors::Attacks
{
	/** @brief Game time since the last load, in seconds. */
	double Now();

	/** @brief For the log while Settings::diagnostics is on. */
	std::string Describe(const RE::TESForm* a_form);
	template <class... Args>
	void Note(std::format_string<Args...> a_text, Args&&... a_values)
	{
		if (Settings::IsDiagnosing())
			logger::info("{:8.2f} {}", Now(), std::format(a_text, std::forward<Args>(a_values)...));
	}

	RE::NiPoint3 GetForward(const RE::Actor& a_actor);
	/** @brief Where it points, up and down included. */
	RE::NiPoint3 GetAim(const RE::TESObjectREFR& a_ref);
	/** @brief The middle of the body: the chest of a Husk or Maiden, the orb of a Mote. */
	RE::NiPoint3 GetCenter(RE::Actor& a_actor);

	/** @brief Alive, loaded and not in the middle of a killing move. */
	bool CanBeHit(RE::Actor& a_actor);
	/** @brief Whom an attack of a_caster hits: his enemies, never his allies or bystanders. */
	bool IsEnemy(RE::Actor& a_caster, RE::Actor& a_target);
	/** @brief The same for what outlives its caster: a dead creature's pool or Collapse is for the player's side. */
	bool IsVictim(RE::Actor& a_caster, RE::Actor& a_target);
	/** @brief Everybody near enough to matter, the player included. */
	void ForEachActor(const std::function<void(RE::Actor&)>& a_visit);

	/** @brief One step along the floor: over steps and slopes. Nothing where a wall or a drop ends the way. */
	std::optional<RE::NiPoint3> StepAlongFloor(const RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction, float a_distance);
	bool IsWayClear(const RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to);

	void ApplyGloom(RE::Actor& a_caster, RE::Actor& a_target);
	/** @brief Sunlight ends an Eclipse. */
	void EndEclipse(RE::FormID a_caster);
	/** @brief A sun spell in flight close to a place: what reaches the King under the floor. */
	bool IsSunSpellNear(const RE::NiPoint3& a_place, float a_distance);
	/** @brief Puts out the torch, Candlelight and any other spell that lights the actor up. */
	void PutOutLight(RE::Actor& a_actor);

	/** @brief True at most once every 8 seconds for a target: a serpent or an archer's pool may come for it now. */
	bool TryGrasping(RE::FormID a_target);

	void StartBreath(RE::Actor& a_caster);
	void StartRing(RE::Actor& a_caster);
	/** @brief The attack of a Mote that has died. */
	void StartCollapse(RE::Actor& a_caster, const RE::NiPoint3& a_center, float a_size, float a_damage);
	/** @brief A pool on the floor that gives Gloom. a_drawn is false where the caster's own place already shows it. */
	void StartPool(RE::Actor& a_caster, const RE::NiPoint3& a_center, bool a_drawn);

	/** @brief How far an Eclipse of this actor has darkened the world, 0 to 1. */
	float GetEclipse(RE::FormID a_caster);

	/** @brief Once a frame: moves everything, hits, and adds the shapes. */
	void Update(float a_frameTime, Visuals::Frame& a_frame);
	void Reset();
}
