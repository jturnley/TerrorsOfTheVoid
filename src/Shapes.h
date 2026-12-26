#pragma once

#include "Visuals.h"

#include <span>

// The forms the attacks take, as pure functions of position and time, with the numbers of the drawing plan in docs/DESIGN.md. Tested offline.
namespace Terrors::Shapes
{
	using Visuals::Point;
	using Visuals::Shape;

	/** @brief Grasping Dark. a_trail: the last points of its head on the floor, newest first, about 25 units apart. a_fade 1 to 0 at its end. */
	Shape Serpent(std::span<const Point> a_trail, float a_time, float a_fade);
	/** @brief Last Breath: a fan 300 units deep whose front travels to 600 as fast as the damage, and thins out there. a_progress 0 to 1. */
	Shape Breath(const Point& a_mouth, const Point& a_direction, float a_progress);
	/** @brief Black Lance: a spear with an ember at the tip. */
	Shape Lance(const Point& a_tip, const Point& a_direction, float a_fade);
	/** @brief Cast Out: a ring from 40 to 140 units, below the knee. a_progress 0 to 1. */
	Shape Ring(const Point& a_center, float a_progress);
	/** @brief Fallen Sun: a_growth 0 to 1 over its flight, a_collapse 0 to 1 while it falls in. Has a glowing rim point. */
	Shape Sun(const Point& a_center, float a_growth, float a_collapse);
	/** @brief Collapse of a Mote without a body of its own any more. a_progress 0 to 1. */
	Shape Implosion(const Point& a_center, float a_size, float a_progress);
	/** @brief Darkness on a target of Gloom. a_strength 0 to 1. */
	Shape Gloom(const Point& a_feet, const Point& a_head, float a_strength);
	/** @brief Smoke along an enchanted blade; a_hit 1 to 0 after a hit: shards for cold, drips for poison. */
	Shape Blade(const Point& a_hilt, const Point& a_tip, bool a_poison, float a_time, float a_hit);
	/** @brief The capsules of a pool on the floor, for ActorLook::isPool. Returns how many. */
	std::uint32_t Pool(const Point& a_center, float a_size, std::span<DarkLightAPI::Capsule> a_capsules);
	/** @brief The capsules of a dead Mote before its Collapse: the orb, and a ring as wide as the Collapse reaches that closes in on it. Returns how many. */
	std::uint32_t Warning(const Point& a_center, float a_size, float a_flare, std::span<DarkLightAPI::Capsule> a_capsules);
}
