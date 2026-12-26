#include "Shapes.h"

#include "Attacks.Rules.h"
#include "Drawing.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// A shape without capsules is finished: nothing is drawn. A shape that is not solid has a black core of fixed density, so it ends by shrinking to
// nothing; a solid one ends by thinning out.
namespace Terrors::Shapes
{
	using namespace Visuals;

	namespace
	{
		constexpr Point kUp{ 0.0f, 0.0f, 1.0f };

		void Add(Shape& a_shape, const Point& a_start, const Point& a_end, float a_radius)
		{
			if (a_shape.capsuleCount < a_shape.capsules.size())
				a_shape.capsules[a_shape.capsuleCount++] = MakeCapsule(a_start, a_end, a_radius);
		}

		void SetGlow(Shape& a_shape, const Point& a_position, float a_brightness, float a_radius, float a_halo)
		{
			a_shape.glowColor = Drawing::kEmberColor;
			a_shape.glowRadius = a_radius;
			a_shape.glowHalo = a_halo;
			a_shape.glows[0] = { { a_position.x, a_position.y, a_position.z }, a_brightness };
		}

		/** @brief The point a_distance along a trail, or its end. */
		Point Along(std::span<const Point> a_trail, float a_distance)
		{
			for (std::size_t i = 1; i < a_trail.size(); ++i) {
				const float length = Length(a_trail[i] - a_trail[i - 1]);
				if (a_distance <= length)
					return length > 1e-3f ? Lerp(a_trail[i - 1], a_trail[i], a_distance / length) : a_trail[i];
				a_distance -= length;
			}
			return a_trail.back();
		}
	}

	Shape Serpent(std::span<const Point> a_trail, float a_time, float a_fade)
	{
		constexpr int   kParts = 10;
		constexpr float kPartLength = 25.0f;
		constexpr float kWave = 9.0f;
		Shape           shape;
		const float     fade = std::clamp(a_fade, 0.0f, 1.0f);
		if (a_trail.empty() || fade <= 0.0f)
			return shape;
		shape.reach = 150.0f;
		shape.strength = 2.0f * fade;
		shape.air = 0.5f;
		shape.smokeReach = 20.0f * fade;
		shape.smokeDensity = 0.2f;

		float length = 0.0f;
		for (std::size_t i = 1; i < a_trail.size(); ++i)
			length += Length(a_trail[i] - a_trail[i - 1]);
		const int  parts = std::clamp(static_cast<int>(std::lround(length / kPartLength)), 1, kParts);
		const auto radiusAt = [](int a_index) { return 12.0f - 5.0f * static_cast<float>(a_index) / static_cast<float>(kParts - 1); };
		const auto at = [&](int a_index) {
			const float distance = std::min(static_cast<float>(a_index) * kPartLength, length);
			const Point heading = Along(a_trail, std::max(distance - 5.0f, 0.0f)) - Along(a_trail, distance + 5.0f);
			const Point side = Normalize(Cross(heading, kUp), {});
			// The head stays where the attack is; the body swings behind it.
			const float wave = kWave * std::min(static_cast<float>(a_index) / 3.0f, 1.0f) * std::sin(static_cast<float>(a_index) * 0.9f - a_time * 10.0f);
			const Point point = Along(a_trail, distance) + side * wave + kUp * (radiusAt(std::min(a_index, kParts - 1)) * 0.6f);
			return Lerp(a_trail.front(), point, fade);
		};
		for (int i = 0; i < parts; ++i)
			Add(shape, at(i), at(i + 1), radiusAt(i) * fade);
		return shape;
	}

	Shape Breath(const Point& a_mouth, const Point& a_direction, float a_progress)
	{
		constexpr int   kRays = 6;
		constexpr int   kDepthParts = 2;
		constexpr float kArrival = (Rules::kBreathTime - Rules::kBreathTail) / Rules::kBreathTime;  // Where its progress has the front at the end of its way
		constexpr float kRange = Rules::kBreathRange;
		constexpr float kDepth = 300.0f;
		constexpr float kHalfAngle = 0.35f;
		Shape           shape;
		if (!(a_progress > 0.0f && a_progress < 1.0f))
			return shape;
		const float fade = std::min(a_progress / 0.1f, 1.0f) * (1.0f - Drawing::Smoothstep(kArrival, 1.0f, a_progress));
		shape.solid = true;
		shape.reach = 250.0f;
		shape.strength = 3.0f * fade;
		shape.air = 0.5f;
		shape.smokeReach = 60.0f;
		shape.smokeDensity = 0.2f * fade;

		const Point forward = Normalize(a_direction, { 0.0f, 1.0f, 0.0f });
		const Point side = Normalize(Cross(forward, kUp), { 1.0f, 0.0f, 0.0f });
		const float front = kRange * std::min(a_progress / kArrival, 1.0f);
		const float back = std::max(front - kDepth, 0.0f);
		for (int ray = 0; ray < kRays; ++ray) {
			const float angle = kHalfAngle * (2.0f * static_cast<float>(ray) / static_cast<float>(kRays - 1) - 1.0f);
			const Point direction = forward * std::cos(angle) + side * std::sin(angle);
			for (int part = 0; part < kDepthParts; ++part) {
				const float start = std::lerp(back, front, static_cast<float>(part) / kDepthParts);
				const float end = std::lerp(back, front, static_cast<float>(part + 1) / kDepthParts);
				Add(shape, a_mouth + direction * start, a_mouth + direction * end, 10.0f + 30.0f * (start + end) * 0.5f / kRange);
			}
		}
		return shape;
	}

	Shape Lance(const Point& a_tip, const Point& a_direction, float a_fade)
	{
		constexpr float kLength = 80.0f;
		constexpr float kRadius = 7.0f;
		Shape           shape;
		const float     fade = std::clamp(a_fade, 0.0f, 1.0f);
		if (fade <= 0.0f)
			return shape;
		shape.reach = 200.0f;
		shape.strength = 3.0f * fade;
		shape.air = 0.5f;
		shape.smokeReach = 25.0f * fade;
		shape.smokeDensity = 0.2f;
		const Point direction = Normalize(a_direction, { 0.0f, 1.0f, 0.0f });
		Add(shape, a_tip - direction * (kRadius * fade), a_tip - direction * ((kLength - kRadius) * fade), kRadius * fade);
		SetGlow(shape, a_tip + direction * 2.0f, 8.0f * fade, 1.5f, 0.05f);
		return shape;
	}

	Shape Ring(const Point& a_center, float a_progress)
	{
		constexpr int   kParts = 12;
		constexpr float kHeight = 20.0f;
		Shape           shape;
		if (!(a_progress >= 0.0f && a_progress < 1.0f))
			return shape;
		const float fade = 1.0f - Drawing::Smoothstep(0.4f, 1.0f, a_progress);
		shape.solid = true;
		shape.reach = 250.0f;
		shape.strength = 3.0f * fade;
		shape.air = 0.5f;
		shape.smokeReach = 40.0f;
		shape.smokeDensity = 0.2f * fade;
		const float radius = 40.0f + 100.0f * a_progress;
		const float thickness = 15.0f - 5.0f * a_progress;
		const auto  at = [&](int a_index) {
            const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(a_index) / kParts;
            return a_center + Point{ radius * std::cos(angle), radius * std::sin(angle), kHeight };
		};
		for (int i = 0; i < kParts; ++i)
			Add(shape, at(i), at(i + 1), thickness);
		return shape;
	}

	Shape Sun(const Point& a_center, float a_growth, float a_collapse)
	{
		Shape       shape;
		const float left = 1.0f - std::clamp(a_collapse, 0.0f, 1.0f);
		if (left <= 0.0f)
			return shape;
		const float radius = (20.0f + 50.0f * std::clamp(a_growth, 0.0f, 1.0f)) * left;
		shape.priority = Priority::kFallenSun;
		shape.reach = 400.0f;
		shape.strength = 4.0f * left;
		shape.air = 0.5f;
		shape.smokeReach = 60.0f * left;
		shape.smokeDensity = 0.2f;
		Add(shape, a_center, a_center, radius);
		// Brightest halfway through the fall, gone at its end.
		SetGlow(shape, a_center + kUp * (radius + 4.0f * left), 8.0f * left * (3.0f - 2.0f * left), 5.0f * left, 0.2f);
		return shape;
	}

	Shape Implosion(const Point& a_center, float a_size, float a_progress)
	{
		Shape shape;
		if (!(a_progress >= 0.0f && a_progress < 1.0f) || a_size <= 0.0f)
			return shape;
		// A short swell, then the fall.
		const float swell = 1.0f + 0.5f * Drawing::Smoothstep(0.0f, 0.3f, a_progress);
		const float left = 1.0f - Drawing::Smoothstep(0.3f, 1.0f, a_progress);
		if (left <= 0.0f)
			return shape;
		shape.reach = 300.0f;
		shape.strength = 2.0f * swell * left;
		shape.air = 1.0f;
		shape.smokeReach = 40.0f * left;
		shape.smokeDensity = 0.2f;
		Add(shape, a_center, a_center, a_size * swell * left);
		SetGlow(shape, a_center, 6.0f * swell * left, 1.5f, 0.1f);
		return shape;
	}

	Shape Gloom(const Point& a_feet, const Point& a_head, float a_strength)
	{
		Shape       shape;
		const float strength = std::clamp(a_strength, 0.0f, 1.0f);
		if (strength <= 0.0f)
			return shape;
		shape.priority = Priority::kGloom;
		shape.solid = true;
		shape.reach = 400.0f;
		shape.strength = 2.0f * strength;
		shape.air = 0.5f;
		Add(shape, a_feet, a_head, 4.0f);
		return shape;
	}

	Shape Blade(const Point& a_hilt, const Point& a_tip, bool a_poison, float a_time, float a_hit)
	{
		constexpr int kShards = 7;
		constexpr int kSlowDrips = 3;
		Shape         shape;
		const float   hit = std::clamp(a_hit, 0.0f, 1.0f);
		shape.priority = Priority::kWeapon;
		shape.solid = true;
		shape.reach = 80.0f;
		shape.strength = 1.0f;
		shape.smokeReach = 15.0f;
		shape.smokeDensity = 0.25f;
		Add(shape, a_hilt, a_tip, 3.0f);
		const Point axis = Normalize(a_tip - a_hilt, kUp);
		if (a_poison) {
			// Three drops always hang from the edge; a hit shakes loose more.
			const int drips = kSlowDrips + static_cast<int>(std::ceil(hit * 4.0f));
			for (int i = 0; i < drips; ++i) {
				const float offset = static_cast<float>(i) * 0.37f;
				const float cycle = a_time * 0.9f + offset;
				const float fall = cycle - std::floor(cycle);
				const float place = 0.25f + 0.7f * (offset * 1.7f - std::floor(offset * 1.7f));
				const Point drop = Lerp(a_hilt, a_tip, place) - kUp * (fall * fall * 30.0f);
				Add(shape, drop, drop - kUp * 4.0f, 2.6f * (1.0f - fall));
			}
		} else if (hit > 0.0f) {
			const Point side = Normalize(Cross(axis, kUp), { 1.0f, 0.0f, 0.0f });
			const Point other = Cross(axis, side);
			for (int i = 0; i < kShards; ++i) {
				const float angle = static_cast<float>(i) * 2.39996f;
				const Point root = Lerp(a_hilt, a_tip, (static_cast<float>(i) + 1.5f) / (kShards + 1.0f));
				const Point direction = Normalize(side * std::cos(angle) + other * std::sin(angle) + axis * 0.5f, kUp);
				Add(shape, root, root + direction * ((9.0f + 2.0f * static_cast<float>(i % 3)) * hit), 2.6f * hit);
			}
		}
		return shape;
	}

	std::uint32_t Pool(const Point& a_center, float a_size, std::span<DarkLightAPI::Capsule> a_capsules)
	{
		constexpr int   kRows = 7;
		constexpr float kSpacing = 20.0f;
		constexpr float kRadius = 75.0f;
		const float     size = std::clamp(a_size, 0.0f, 1.0f);
		if (!(size > 0.0f))
			return 0;
		// Rows side by side, from the middle outwards, so that fewer capsules still make a pool.
		std::uint32_t count = 0;
		for (int i = 0; i < kRows && count < a_capsules.size(); ++i) {
			const float offset = kSpacing * static_cast<float>((i + 1) / 2) * (i % 2 == 0 ? 1.0f : -1.0f);
			const float half = std::sqrt(kRadius * kRadius - offset * offset);
			const Point middle = a_center + Point{ 0.0f, offset * size, 4.0f * size };
			a_capsules[count++] = MakeCapsule(middle - Point{ half * size, 0.0f, 0.0f }, middle + Point{ half * size, 0.0f, 0.0f }, 11.0f * size);
		}
		return count;
	}

	std::uint32_t Warning(const Point& a_center, float a_size, float a_flare, std::span<DarkLightAPI::Capsule> a_capsules)
	{
		constexpr float kThickness = 10.0f;
		if (a_capsules.size() < 4 || a_size <= 0.0f)
			return 0;
		const float flare = std::clamp(a_flare, 0.0f, 1.0f);
		const float radius = Rules::kCollapseRange * (1.0f - flare * flare * flare);
		const float thickness = kThickness * std::min(flare / 0.05f, 1.0f);
		const auto  parts = static_cast<std::uint32_t>(a_capsules.size()) - 1;
		const auto  at = [&](std::uint32_t a_index) {
			const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(a_index) / static_cast<float>(parts);
			return a_center + Point{ radius * std::cos(angle), radius * std::sin(angle), 0.0f };
		};
		a_capsules[0] = MakeCapsule(a_center, a_center, a_size);
		for (std::uint32_t i = 0; i < parts; ++i)
			a_capsules[i + 1] = MakeCapsule(at(i), at(i + 1), thickness);
		return parts + 1;
	}
}
