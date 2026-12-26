#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

// The timers and numbers of docs/DESIGN.md that need nothing from the game, for the offline tests. Times are seconds of game time since the last load.
namespace Terrors::Rules
{
	// Limits for the whole group
	inline constexpr float kGraspingInterval = 8.0f;  // Per target
	inline constexpr float kStaggerInterval = 4.0f;   // Per target
	inline constexpr float kCollapseInterval = 1.0f;  // Per target
	inline constexpr float kRingSerpentInterval = 4.0f;
	inline constexpr float kGloomTime = 6.0f;

	// Grasping Dark
	inline constexpr float kSerpentSpeed = 600.0f;
	inline constexpr float kSerpentRange = 900.0f;
	inline constexpr float kSerpentRadius = 20.0f;  // Of the head and the thick of its smoke; the target's own width comes on top
	inline constexpr float kSerpentHeight = 80.0f;
	inline constexpr float kSerpentLength = 250.0f;
	inline constexpr float kTrailSpacing = 25.0f;

	// Pools
	inline constexpr float kPoolTime = 5.0f;
	inline constexpr float kPoolRadius = 80.0f;

	// Last Breath
	inline constexpr float kInhaleTime = 0.5f;
	inline constexpr float kExhaleLimit = 2.0f;    // The game says when the breath leaves the mouth. If it never does, by then
	inline constexpr float kBreathRange = 600.0f;
	inline constexpr float kBreathSpeed = 600.0f;  // As the projectile that does the damage
	inline constexpr float kBreathTail = 0.25f;    // Until the smoke has thinned out at the end of its way
	inline constexpr float kBreathTime = kBreathRange / kBreathSpeed + kBreathTail;

	// Maiden
	inline constexpr float kWindup = 1.3f;
	inline constexpr float kPushTime = 0.4f;
	inline constexpr float kPushRange = 130.0f;    // On the floor, from her middle to the target's
	inline constexpr float kPushHeight = 150.0f;   // She hovers
	inline constexpr float kPushInterval = 8.0f;
	inline constexpr float kPushDelay = 0.1f;      // Until her hands are free of the spell she was casting
	inline constexpr float kPushPatience = 0.8f;   // Then she goes back to her spells
	inline constexpr float kPushRetry = 6.0f;
	inline constexpr float kEclipseRange = 900.0f;
	inline constexpr float kEclipseTime = 4.0f;
	inline constexpr float kEclipseInterval = 30.0f;
	inline constexpr float kEclipseGathered = 0.4f;  // How much of it is there at the end of the wind-up
	inline constexpr float kEclipseSunGap = 6.0f;
	inline constexpr float kSunSpeed = 130.0f;
	inline constexpr float kSunTime = 6.0f;
	inline constexpr float kSunCollapseTime = 0.5f;
	inline constexpr float kSunBurstRange = 350.0f;
	inline constexpr float kSunHealth = 0.5f;
	inline constexpr float kDevourRange = 600.0f;
	inline constexpr float kDevourInterval = 12.0f;
	inline constexpr float kDevourHealth = 0.6f;
	inline constexpr std::uint32_t kDevourLimit = 2;

	// Mote
	inline constexpr std::uint32_t kMaxFeedings = 3;
	inline constexpr float kCollapseDelay = 0.8f;
	inline constexpr float kCollapseRange = 150.0f;
	inline constexpr float kImplosionTime = 0.4f;

	// King
	inline constexpr float kPassageTime = 2.0f;

	// The night a fight against Husks brings
	inline constexpr float kNightRange = 2500.0f;     // Full up to here from the player
	inline constexpr float kNightEnd = 4000.0f;
	inline constexpr float kNightFall = 2.5f;         // Seconds
	inline constexpr float kNightLift = 5.0f;
	inline constexpr float kNightPerHusk = 0.1f;      // What every further one adds
	inline constexpr float kNightlight = 0.3f;        // Share of it that is left to take after sunset

	// Sunlight
	inline constexpr float kBurnTime = 4.0f;       // Without its darkness, after every touch of sunlight
	inline constexpr float kSunBonus = 0.5f;       // Of the sun damage, on top
	inline constexpr float kSunLeast = 5.0f;
	inline constexpr float kSunHitInterval = 0.5f; // For streams and auras
	inline constexpr float kDawnTime = 4.0f;       // The night stays torn open
	inline constexpr float kDawnBreak = 0.3f;      // Seconds until the light is back
	inline constexpr float kSunReach = 250.0f;     // Of an aura, on a King under the floor
	inline constexpr float kSunTouch = 90.0f;      // Of a sun spell in flight, on a Fallen Sun

	inline float GetSunBonus(float a_damage) { return (std::max)(a_damage * kSunBonus, kSunLeast); }

	/** @brief How much of its darkness is burnt away, 0 to 1. a_left: seconds since the touch, counted down from kBurnTime. */
	inline float GetBurnt(float a_left)
	{
		return std::clamp(a_left, 0.0f, 1.0f);
	}

	/** @brief a_share: of the strongest Husk in the fight, already less for a distant one. */
	inline float GetNight(float a_share, std::uint32_t a_count)
	{
		return a_count == 0 ? 0.0f : (std::min)(a_share + kNightPerHusk * static_cast<float>(a_count - 1), 1.0f);
	}

	inline float MoveNight(float a_night, float a_wanted, float a_frameTime, bool a_isTorn = false)
	{
		if (a_isTorn)
			return (std::max)(a_night - a_frameTime / kDawnBreak, 0.0f);
		return a_night < a_wanted ? (std::min)(a_night + a_frameTime / kNightFall, a_wanted) : (std::max)(a_night - a_frameTime / kNightLift, a_wanted);
	}

	/** @brief 1 by day, 0 at night, for an hour from 0 to 24. */
	inline float GetDaylight(float a_hour)
	{
		const float hour = std::clamp(a_hour, 0.0f, 24.0f);
		return (std::min)(std::clamp((hour - 5.0f) / 2.0f, 0.0f, 1.0f), std::clamp((21.0f - hour) / 2.0f, 0.0f, 1.0f));
	}

	/** @brief What Variable06 of a creature holds. */
	enum StateBit : std::uint32_t
	{
		kSunUsed = 1,
		kPassageFirst = 2,
		kPassageSecond = 4,
		kDeathHandled = 8,
		kBuried = 16,   // Inside the Black Passage: a save made then must dig him out again
		kDevoured = 32,  // Eaten by a Maiden: no Collapse and no loot
		kOwesEmber = 64  // A dead Mote whose ember is not on the ground yet
	};

	inline float Ramp(float a_start, float a_end, float a_value)
	{
		const float share = std::clamp((a_value - a_start) / (a_end - a_start), 0.0f, 1.0f);
		return share * share * (3.0f - 2.0f * share);
	}

	/** @brief Grows from 0 to 1, stays, and is gone at a_total. */
	inline float Envelope(float a_age, float a_rise, float a_fall, float a_total)
	{
		if (a_age < 0.0f || a_age >= a_total)
			return 0.0f;
		return Ramp(0.0f, a_rise, a_age) * (1.0f - Ramp(a_total - a_fall, a_total, a_age));
	}

	/** @brief An Eclipse from the moment it is cast. a_gathered: the darkness that is already there, so that no light flashes back in between. */
	inline float GetEclipseShare(float a_age, float a_gathered)
	{
		if (a_age < 0.0f || a_age >= kEclipseTime)
			return 0.0f;
		return (a_gathered + (1.0f - a_gathered) * Ramp(0.0f, 0.15f, a_age)) * (1.0f - Ramp(kEclipseTime - 1.0f, kEclipseTime, a_age));
	}

	inline float GetDiveScale(std::uint32_t a_feedings)
	{
		return 1.0f + 0.25f * static_cast<float>((std::min)(a_feedings, kMaxFeedings));
	}

	inline float GetCollapseDamage(bool a_elder, std::uint32_t a_feedings)
	{
		const auto feedings = static_cast<float>((std::min)(a_feedings, kMaxFeedings));
		return a_elder ? 20.0f + 10.0f * feedings : 8.0f + 5.0f * feedings;
	}

	/** @brief A Mote that eats a light grows two steps at once. */
	inline std::uint32_t Feed(std::uint32_t a_feedings, bool a_ateLight)
	{
		return (std::min)(a_feedings + (a_ateLight ? 2u : 1u), kMaxFeedings);
	}

	/** @brief The share of her full health a Maiden gets back. */
	inline float GetDevourHeal(std::uint32_t a_feedings)
	{
		return 0.15f + 0.03f * static_cast<float>((std::min)(a_feedings, kMaxFeedings));
	}

	/** @brief Fallen Sun: full at its heart, a quarter at the edge, nothing beyond. */
	inline float GetSunShare(float a_distance)
	{
		if (a_distance > kSunBurstRange)
			return 0.0f;
		return 1.0f - 0.75f * (std::max)(a_distance, 0.0f) / kSunBurstRange;
	}

	/** @brief The bits of the Black Passages due at this share of health. Falling past both thresholds at once gives one passage. */
	inline std::uint32_t GetDuePassage(float a_healthShare, std::uint32_t a_bits)
	{
		if (a_healthShare <= 1.0f / 3.0f && !(a_bits & kPassageSecond))
			return kPassageFirst | kPassageSecond;
		if (a_healthShare <= 2.0f / 3.0f && !(a_bits & (kPassageFirst | kPassageSecond)))
			return kPassageFirst;
		return 0;
	}

	/** @brief Whether a melee attack lands between two looks at the game's attack state (2 swing, 3 hit, 4 next attack, 5 follow through). */
	inline bool HasLanded(std::uint32_t a_before, std::uint32_t a_now)
	{
		const auto landed = [](std::uint32_t a_state) { return a_state >= 3 && a_state <= 5; };
		return landed(a_now) && !landed(a_before);
	}

	/** @brief "At most once in so many seconds" for each target. */
	class Cooldowns
	{
	public:
		/** @brief True, and the wait starts again, when the last time is long enough ago. */
		bool Try(std::uint32_t a_target, double a_now, float a_interval)
		{
			if (GetRemaining(a_target, a_now, a_interval) > 0.0f)
				return false;
			Start(a_target, a_now);
			return true;
		}
		void Start(std::uint32_t a_target, double a_now) { last[a_target] = a_now; }
		float GetRemaining(std::uint32_t a_target, double a_now, float a_interval) const
		{
			const auto entry = last.find(a_target);
			return entry == last.end() ? 0.0f : (std::max)(0.0f, static_cast<float>(entry->second + a_interval - a_now));
		}
		void Prune(double a_now, float a_interval)
		{
			std::erase_if(last, [&](const auto& a_entry) { return a_entry.second + a_interval <= a_now; });
		}
		void Clear() { last.clear(); }

	private:
		std::unordered_map<std::uint32_t, double> last;
	};

	enum class Special : std::uint8_t
	{
		kNone,
		kEclipse,
		kFallenSun,
		kDevour
	};

	/** @brief When a Maiden may use which of her special spells. */
	class MaidenPlan
	{
	public:
		struct View
		{
			float healthShare = 1.0f;
			bool  sunUsed = false;
			bool  targetInRange = false;  // Of Eclipse
			bool  hasMote = false;
		};

		/** @brief a_targetHasLight: putting it out is her first job. a_devours: how often she has eaten in this fight, after loading a save. */
		void EnterCombat(double a_now, bool a_targetHasLight, std::uint32_t a_devours = 0)
		{
			devours = a_devours;
			nextEclipse = (std::max)(nextEclipse, a_now + (a_targetHasLight ? 2.0 : 8.0));
		}

		Special Choose(double a_now, const View& a_view) const
		{
			if (a_view.healthShare <= kSunHealth && !a_view.sunUsed && a_now >= retry && a_now >= lastEclipse + kEclipseSunGap)
				return Special::kFallenSun;
			if (a_view.healthShare < kDevourHealth && a_view.hasMote && devours < kDevourLimit && a_now >= nextDevour)
				return Special::kDevour;
			if (a_view.targetInRange && a_now >= nextEclipse && a_now >= lastSun + kEclipseSunGap)
				return Special::kEclipse;
			return Special::kNone;
		}

		/** @brief The spell went off. */
		void Fired(Special a_special, double a_now)
		{
			switch (a_special) {
			case Special::kEclipse:
				lastEclipse = a_now;
				nextEclipse = a_now + kEclipseInterval;
				break;
			case Special::kFallenSun:
				lastSun = a_now;
				break;
			case Special::kDevour:
				++devours;
				nextDevour = a_now + kDevourInterval;
				break;
			default:
				break;
			}
		}

		std::uint32_t GetDevours() const { return devours; }

		/** @brief She was interrupted, or never got to cast it. */
		void Failed(Special a_special, double a_now)
		{
			if (a_special == Special::kDevour)
				nextDevour = a_now + kDevourInterval;
			else if (a_special == Special::kEclipse)
				nextEclipse = a_now + 4.0;
			else
				retry = a_now + 3.0;
		}

	private:
		static constexpr double kNever = -1.0e9;

		double        nextEclipse = 0.0;
		double        nextDevour = 0.0;
		double        retry = 0.0;
		double        lastEclipse = kNever;
		double        lastSun = kNever;
		std::uint32_t devours = 0;
	};
}
