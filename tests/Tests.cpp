// Offline tests: the numbers and timers of the attacks, their shapes, who gets one of Dark Light's places, and what keeps the screen readable.
#include "Attacks.Rules.h"
#include "Drawing.h"
#include "Shapes.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>

namespace
{
	using namespace Terrors;
	using namespace Terrors::Visuals;
	using Drawing::Claim;
	using Drawing::Request;

	int failures = 0;

	void Check(bool a_passed, const std::string& a_what)
	{
		std::printf("%s %s\n", a_passed ? "ok  " : "FAIL", a_what.c_str());
		failures += !a_passed;
	}

	bool Near(float a_value, float a_expected, float a_error = 0.01f)
	{
		return std::abs(a_value - a_expected) <= a_error;
	}

	Point Start(const DarkLightAPI::Capsule& a_capsule) { return { a_capsule.start[0], a_capsule.start[1], a_capsule.start[2] }; }
	Point End(const DarkLightAPI::Capsule& a_capsule) { return { a_capsule.end[0], a_capsule.end[1], a_capsule.end[2] }; }

	/**
	 * @brief The thinnest of the first a_count capsules in steps of Dark Light's march: 32 through the sphere around the box of the whole shape and its
	 * smoke. From 1 on, every ray through a capsule's axis meets it at least once; below, it breaks up into grains.
	 */
	float GetThinnest(const Shape& a_shape, std::uint32_t a_count = DarkLightAPI::kMaxCapsulesPerBody)
	{
		Point low{ 1e9f, 1e9f, 1e9f };
		Point high{ -1e9f, -1e9f, -1e9f };
		float thinnest = 1e9f;
		for (std::uint32_t i = 0; i < a_shape.capsuleCount; ++i) {
			const auto& capsule = a_shape.capsules[i];
			for (const Point& point : { Start(capsule), End(capsule) }) {
				low = { std::min(low.x, point.x - capsule.radius), std::min(low.y, point.y - capsule.radius), std::min(low.z, point.z - capsule.radius) };
				high = { std::max(high.x, point.x + capsule.radius), std::max(high.y, point.y + capsule.radius), std::max(high.z, point.z + capsule.radius) };
			}
			if (i < a_count)
				thinnest = std::min(thinnest, capsule.radius);
		}
		const float step = (Length(high - low) * 0.5f + a_shape.smokeReach) * 2.0f / 32.0f;
		return thinnest * 2.0f / step;
	}

	/** @brief Runs a shape over its whole life: always drawable or finished, coarse enough for the march, and finished at the end without a jump. */
	void CheckLife(const std::string& a_name, bool a_solid, const std::function<Shape(float)>& a_at)
	{
		constexpr int kSteps = 400;
		bool          usable = true;
		bool          sameKind = true;
		float         thinnest = 1e9f;
		for (int i = 0; i < kSteps; ++i) {
			const auto shape = a_at(static_cast<float>(i) / kSteps);
			if (shape.capsuleCount == 0)
				continue;
			usable &= Drawing::IsUsable(shape);
			sameKind &= shape.solid == a_solid;
			// Once nearly gone, a solid shape cannot be seen, whatever its form, and any other is smaller than a hand.
			if (static_cast<float>(i) / kSteps < 0.8f)
				thinnest = std::min(thinnest, GetThinnest(shape));
		}
		Check(usable && sameKind, a_name + ": usable at every moment");
		Check(thinnest >= 1.0f, a_name + ": no capsule thinner than a step of the march (" + std::to_string(thinnest) + ")");
		const auto late = a_at(0.995f);
		float      radius = 0.0f;
		for (std::uint32_t i = 0; i < late.capsuleCount; ++i)
			radius = std::max(radius, late.capsules[i].radius);
		Check(late.strength < 0.1f && (a_solid ? late.smokeDensity < 0.01f : radius < 1.0f), a_name + ": fades to nothing");
		Check(a_at(1.0f).capsuleCount == 0, a_name + ": nothing is left at the end");
	}

	std::vector<Point> MakeTrail(int a_count, float a_spacing)
	{
		std::vector<Point> trail;
		for (int i = 0; i < a_count; ++i)
			trail.push_back({ 1000.0f - a_spacing * static_cast<float>(i), 500.0f, i > 4 ? 30.0f : 0.0f });  // Over a step
		return trail;
	}

	void TestSerpent()
	{
		const auto trail = MakeTrail(14, 25.0f);
		const auto shape = Shapes::Serpent(trail, 1.0f, 1.0f);
		Check(shape.capsuleCount == 10 && !shape.solid, "serpent: 10 capsules");
		Check(shape.capsules[0].radius == 12.0f && Near(shape.capsules[9].radius, 7.0f), "serpent: 12 thick at the head, 7 at the tail");
		Check(Near(Start(shape.capsules[0]).x, 1000.0f) && Near(Start(shape.capsules[0]).y, 500.0f), "serpent: the head is where the attack is");
		Check(Near(1000.0f - End(shape.capsules[9]).x, 250.0f, 45.0f), "serpent: about 250 long");
		bool joined = true;
		bool waves = false;
		for (std::uint32_t i = 1; i < shape.capsuleCount; ++i) {
			joined &= Length(Start(shape.capsules[i]) - End(shape.capsules[i - 1])) < 0.01f;
			waves |= std::abs(Start(shape.capsules[i]).y - 500.0f) > 5.0f;
		}
		Check(joined && waves, "serpent: one joined body that waves sideways");
		Check(shape.reach == 150.0f && shape.strength == 2.0f && shape.air == 0.5f && shape.smokeReach == 20.0f && shape.smokeDensity == 0.2f, "serpent: values of the plan");
		CheckLife("serpent", false, [&](float a_time) { return Shapes::Serpent(trail, a_time * 5.0f, 1.0f - a_time); });
		Check(Shapes::Serpent({}, 0.0f, 1.0f).capsuleCount == 0, "serpent: no trail, no shape");
		const std::vector<Point> still(5, Point{ 1.0f, 2.0f, 3.0f });
		Check(Drawing::IsUsable(Shapes::Serpent(std::span(still).first(1), 0.0f, 1.0f)) && Drawing::IsUsable(Shapes::Serpent(still, 0.0f, 1.0f)), "serpent: a trail that has not moved yet");
		Check(Shapes::Serpent(MakeTrail(4, 25.0f), 0.0f, 1.0f).capsuleCount == 3, "serpent: grows with its trail");
	}

	void TestAttacks()
	{
		const Point mouth{ 100.0f, 200.0f, 110.0f };
		const Point direction{ 0.6f, 0.75f, -0.2f };
		const auto  breath = Shapes::Breath(mouth, direction, 0.6f / Rules::kBreathTime);
		float       nearest = 1e9f;
		float       furthest = 0.0f;
		for (std::uint32_t i = 0; i < breath.capsuleCount; ++i) {
			nearest = std::min(nearest, Length(Start(breath.capsules[i]) - mouth));
			furthest = std::max(furthest, Length(End(breath.capsules[i]) - mouth));
		}
		Check(breath.capsuleCount == 12 && Near(nearest, 60.0f, 0.5f) && Near(furthest, 360.0f, 0.5f), "breath: 300 deep, after 0.6 seconds where the damage is");
		const auto arrived = Shapes::Breath(mouth, direction, 1.0f / Rules::kBreathTime);
		Check(Near(Length(End(arrived.capsules[1]) - mouth), 600.0f, 0.5f) && Near(arrived.smokeDensity, 0.2f, 0.001f), "breath: still thick when it arrives at 600");
		CheckLife("breath", true, [&](float a_time) { return Shapes::Breath(mouth, direction, a_time); });
		Check(Drawing::IsUsable(Shapes::Breath(mouth, {}, 0.5f)) && Drawing::IsUsable(Shapes::Breath(mouth, { 0.0f, 0.0f, -1.0f }, 0.5f)), "breath: any direction");

		const auto lance = Shapes::Lance(mouth, direction, 1.0f);
		Check(lance.capsuleCount == 1 && lance.capsules[0].radius == 7.0f && Near(Length(Start(lance.capsules[0]) - End(lance.capsules[0])) + 14.0f, 80.0f), "lance: 80 long, 7 thick");
		Check(lance.glows[0].brightness > 0.0f && lance.glows[1].brightness == 0.0f, "lance: one ember");
		CheckLife("lance", false, [&](float a_time) { return Shapes::Lance(mouth, direction, 1.0f - a_time); });

		const auto ringStart = Shapes::Ring(mouth, 0.0f);
		const auto ringLate = Shapes::Ring(mouth, 0.99f);
		const auto width = [&](const Shape& a_ring) { return std::hypot(Start(a_ring.capsules[0]).x - mouth.x, Start(a_ring.capsules[0]).y - mouth.y); };
		Check(ringStart.capsuleCount == 12 && Near(width(ringStart), 40.0f) && Near(width(ringLate), 139.0f, 0.1f), "ring: 12 capsules, from 40 to 140");
		Check(ringStart.capsules[0].radius <= 15.0f && ringLate.capsules[0].radius >= 10.0f, "ring: 10 to 15 thick");
		Check(Start(ringStart.capsules[0]).z + ringStart.capsules[0].radius - mouth.z < 40.0f, "ring: below the knee");
		CheckLife("ring", true, [&](float a_time) { return Shapes::Ring(mouth, a_time); });

		Check(Shapes::Sun(mouth, 0.0f, 0.0f).capsules[0].radius == 20.0f && Shapes::Sun(mouth, 1.0f, 0.0f).capsules[0].radius == 70.0f, "sun: grows from 20 to 70");
		const auto sun = Shapes::Sun(mouth, 1.0f, 0.0f);
		Check(sun.priority == Priority::kFallenSun && sun.glows[0].brightness > 0.0f && sun.glows[0].position[2] > mouth.z + 70.0f, "sun: a glowing point on its rim");
		CheckLife("sun", false, [&](float a_time) { return Shapes::Sun(mouth, 1.0f, a_time); });
		CheckLife("implosion", false, [&](float a_time) { return Shapes::Implosion(mouth, 12.0f, a_time); });
		Check(Shapes::Implosion(mouth, 0.0f, 0.5f).capsuleCount == 0, "implosion: of nothing");
	}

	void TestAttached()
	{
		const Point feet{ 0.0f, 0.0f, 0.0f };
		const Point head{ 0.0f, 0.0f, 120.0f };
		const auto  gloom = Shapes::Gloom(feet, head, 0.5f);
		Check(gloom.capsuleCount == 1 && gloom.solid && gloom.smokeDensity == 0.0f && gloom.strength == 1.0f && gloom.priority == Priority::kGloom, "gloom: dims without a body");
		Check(Shapes::Gloom(feet, head, 0.0f).capsuleCount == 0, "gloom: ends");

		const Point hilt{ 0.0f, 0.0f, 80.0f };
		const Point tip{ 70.0f, 0.0f, 80.0f };
		bool        usable = true;
		bool        reallySolid = true;
		float       thinnest = 1e9f;
		for (int i = 0; i < 300; ++i) {
			for (const bool poison : { false, true }) {
				for (const float hit : { 0.0f, 0.3f, 1.0f }) {
					const auto blade = Shapes::Blade(hilt, tip, poison, static_cast<float>(i) * 0.03f, hit);
					usable &= Drawing::IsUsable(blade) && blade.priority == Priority::kWeapon;
					reallySolid &= blade.solid;
					thinnest = std::min(thinnest, GetThinnest(blade, 1));
				}
			}
		}
		Check(usable && reallySolid, "blade: usable at every moment");
		Check(thinnest >= 1.0f, "blade: its smoke is not thinner than a step (" + std::to_string(thinnest) + ")");
		Check(Shapes::Blade(hilt, tip, false, 0.0f, 0.0f).capsuleCount == 1 && Shapes::Blade(hilt, tip, false, 0.0f, 1.0f).capsuleCount == 8, "blade: shards only after a hit");
		Check(Shapes::Blade(hilt, tip, true, 0.0f, 0.0f).capsuleCount == 4 && Shapes::Blade(hilt, tip, true, 0.0f, 1.0f).capsuleCount == 8, "blade: poison drips, more after a hit");
		Check(Drawing::IsUsable(Shapes::Blade(hilt, hilt, false, 0.0f, 1.0f)) && Drawing::IsUsable(Shapes::Blade(feet, head, false, 0.0f, 1.0f)), "blade: any direction, even none");
	}

	void TestPool()
	{
		const Point center{ 10.0f, 20.0f, 30.0f };
		Shape       pool;
		pool.smokeReach = 25.0f;
		pool.capsuleCount = Shapes::Pool(center, 1.0f, pool.capsules);
		bool isFlat = pool.capsuleCount > 0;
		for (std::uint32_t i = 0; i < pool.capsuleCount; ++i) {
			const auto& capsule = pool.capsules[i];
			isFlat &= capsule.radius >= 10.0f && capsule.radius <= 12.0f && capsule.start[2] == capsule.end[2] && capsule.start[2] - center.z >= 3.0f && capsule.start[2] - center.z <= 5.0f;
		}
		Check(isFlat, "pool: flat on the floor, 10 to 12 thick, its axis 3 to 5 above");
		bool isSpaced = true;
		for (std::uint32_t i = 0; i < pool.capsuleCount; ++i) {
			float nearest = 1e9f;
			for (std::uint32_t j = 0; j < pool.capsuleCount; ++j) {
				if (i != j)
					nearest = std::min(nearest, std::abs(pool.capsules[i].start[1] - pool.capsules[j].start[1]));
			}
			isSpaced &= Near(nearest, 20.0f);
		}
		Check(isSpaced, "pool: rows 20 apart");
		Check(GetThinnest(pool) >= 1.0f, "pool: no row thinner than a step (" + std::to_string(GetThinnest(pool)) + ")");
		std::array<DarkLightAPI::Capsule, 3> few{};
		Check(Shapes::Pool(center, 0.0f, pool.capsules) == 0 && Shapes::Pool(center, 1.0f, few) == 3 && Shapes::Pool(center, 1.0f, {}) == 0, "pool: none, or only as many as there is room for");
		Shapes::Pool(center, 0.01f, pool.capsules);
		Check(pool.capsules[0].radius < 0.2f && std::abs(pool.capsules[0].start[0] - center.x) < 1.0f, "pool: shrinks to nothing");
	}

	void TestWarning()
	{
		const Point center{ 10.0f, 20.0f, 100.0f };
		bool        usable = true;
		float       thinnest = 1e9f;
		float       width = 1e9f;
		bool        closes = true;
		for (int i = 1; i <= 100; ++i) {
			const float flare = static_cast<float>(i) / 100.0f;
			Shape       shape;
			shape.smokeReach = 40.0f;
			shape.capsuleCount = Shapes::Warning(center, 12.0f, flare, shape.capsules);
			usable &= Drawing::IsUsable(shape) && shape.capsuleCount == 12 && shape.capsules[0].radius == 12.0f;
			const float current = Length(Start(shape.capsules[1]) - center);
			closes &= current <= width;
			width = current;
			if (i == 5)
				Check(Near(width, Rules::kCollapseRange, 1.0f), "warning: the ring shows how far the Collapse reaches");
			if (i >= 5)
				thinnest = std::min(thinnest, GetThinnest(shape));
		}
		Check(usable && closes && Near(width, 0.0f), "warning: usable at every moment, and it closes in on the orb");
		Check(thinnest >= 1.0f, "warning: not thinner than a step (" + std::to_string(thinnest) + ")");
	}

	void TestMote()
	{
		const Point center{ 0.0f, 0.0f, 100.0f };
		const Point maiden{ 550.0f, 100.0f, 150.0f };
		for (std::uint32_t feedings = 0; feedings <= 3; ++feedings) {
			bool  usable = true;
			bool  arrives = true;
			float thinnest = 1e9f;
			float thinnestTether = 1e9f;
			for (int i = 0; i < 200; ++i) {
				Shape mote;
				mote.smokeReach = 40.0f;
				const float radius = 12.0f * (1.0f + 0.2f * static_cast<float>(feedings));
				mote.capsuleCount = Drawing::PlaceMote(center, radius, feedings, static_cast<float>(i) * 0.05f, nullptr, mote.capsules);
				usable &= Drawing::IsUsable(mote) && mote.capsuleCount == 4 + 2 * feedings;
				thinnest = std::min(thinnest, GetThinnest(mote));
				mote.capsuleCount = Drawing::PlaceMote(center, radius, feedings, static_cast<float>(i) * 0.05f, &maiden, mote.capsules);
				usable &= Drawing::IsUsable(mote);
				const auto& last = mote.capsules[mote.capsuleCount - 1];
				arrives &= Length(End(last) - maiden) < 0.1f;
				std::swap(mote.capsules[0], mote.capsules[mote.capsuleCount - 1]);
				thinnestTether = std::min(thinnestTether, GetThinnest(mote, 1));
			}
			const auto name = "mote fed " + std::to_string(feedings) + " times: ";
			Check(usable && arrives, name + "usable, and its tether reaches the Maiden");
			Check(thinnest >= 1.0f && thinnestTether >= 1.0f, name + "not thinner than a step (" + std::to_string(thinnest) + ", tether " + std::to_string(thinnestTether) + ")");
		}
		std::array<DarkLightAPI::Capsule, 12> capsules{};
		Check(Drawing::PlaceMote(center, 0.0f, 3, 0.0f, nullptr, capsules) == 0, "mote: gone at size 0");
	}

	std::vector<Claim> GetClaims(std::span<const Request> a_requests, std::span<const std::size_t> a_places)
	{
		std::vector<Claim> claims;
		for (const auto index : a_places)
			claims.push_back(a_requests[index].claim);
		return claims;
	}

	void TestPlaces()
	{
		using enum Claim;
		const auto count = [](const std::vector<Claim>& a_claims, Claim a_claim) { return std::ranges::count(a_claims, a_claim); };
		{
			std::vector<Request> all;
			for (int i = 0; i < 10; ++i) {
				const auto distance = static_cast<float>(i);
				all.insert(all.end(), { { kGloom, true, distance }, { kWeapon, true, distance }, { kCreature, true, distance }, { kAttack, true, distance } });
			}
			all.push_back({ kSun, false, 3000.0f });
			all.push_back({ kWearer, true, 0.0f });
			const auto claims = GetClaims(all, Drawing::SharePlaces(all));
			Check(claims == std::vector{ kWearer, kSun, kAttack, kAttack, kCreature, kCreature, kCreature, kCreature }, "places: the wearer, 3 attacks with the sun among them, then creatures");
		}
		{
			const std::vector<Request> few{ { kGloom, true, 1.0f }, { kWeapon, true, 9.0f }, { kCreature, false, 5.0f }, { kGloom, true, 2.0f }, { kWeapon, true, 3.0f } };
			Check(Drawing::SharePlaces(few) == std::vector<std::size_t>{ 2, 4, 1, 0, 3 }, "places: weapons, then Gloom, take what is left, the nearest first");
		}
		{
			const std::vector<Request> creatures{ { kCreature, false, 10.0f }, { kCreature, true, 900.0f }, { kCreature, true, 100.0f }, { kCreature, false, 5.0f } };
			Check(Drawing::SharePlaces(creatures) == std::vector<std::size_t>{ 2, 1, 3, 0 }, "places: creatures in sight before those behind walls, then by distance");
			Check(Drawing::SharePlaces(creatures, 2) == std::vector<std::size_t>{ 2, 1 }, "places: fewer places");
		}
		{
			std::vector<Request> crowd(12, Request{ kCreature, true, 100.0f });
			crowd.push_back({ kWeapon, true, 1.0f });
			crowd.push_back({ kGloom, true, 1.0f });
			const auto claims = GetClaims(crowd, Drawing::SharePlaces(crowd));
			Check(claims.size() == 8 && count(claims, kCreature) == 8, "places: a crowd leaves nothing for weapons and Gloom");
			std::vector<Request> attacks(9, Request{ kAttack, true, 1.0f });
			Check(Drawing::SharePlaces(attacks).size() == 3, "places: never more than 3 attacks, even with room");
			Check(Drawing::SharePlaces({}).empty(), "places: nothing to draw");
		}
	}

	Shape MakeOrb(const Point& a_center, float a_radius, float a_reach, float a_strength)
	{
		Shape shape;
		shape.capsules[0] = MakeCapsule(a_center, a_center, a_radius);
		shape.capsuleCount = 1;
		shape.reach = a_reach;
		shape.strength = a_strength;
		shape.air = 1.0f;
		shape.smokeDensity = 0.2f;
		return shape;
	}

	void TestScreen()
	{
		const auto brightness = [](float a_darkness) { return std::exp(-a_darkness / 1.6f); };
		{
			// Eclipse at its worst, with a full house around the player.
			std::vector<Shape> shapes(7, MakeOrb({ 60.0f, 0.0f, 0.0f }, 12.0f, 200.0f, 3.0f));
			shapes.push_back(MakeOrb({ 100.0f, 0.0f, 0.0f }, 12.0f, 1500.0f, 6.0f));
			const std::array points{ Point{}, Point{ 0.0f, 0.0f, 100.0f } };
			Check(brightness(Drawing::GetDarkness(shapes, points[0])) < 0.1f, "screen: without the limit it would be black");
			Drawing::KeepBrightness(shapes, points);
			Check(Near(brightness(Drawing::GetDarkness(shapes, points[0])), 0.15f, 0.001f) && brightness(Drawing::GetDarkness(shapes, points[1])) >= 0.1499f, "screen: 15% of the brightness is kept");
			Check(Near(shapes[7].strength / shapes[0].strength, 2.0f), "screen: all are weakened alike");
			std::vector<Shape> weak{ MakeOrb({ 300.0f, 0.0f, 0.0f }, 12.0f, 600.0f, 2.0f) };
			Drawing::KeepBrightness(weak, points);
			Check(weak[0].strength == 2.0f, "screen: a weak darkness stays as it is");
			Check(Drawing::GetDarkness(weak, { -400.0f, 0.0f, 0.0f }) == 0.0f, "screen: nothing beyond the reach");
		}
		{
			auto orb = MakeOrb({ 30.0f, 0.0f, 0.0f }, 60.0f, 200.0f, 3.0f);
			Drawing::ThinNearCamera(orb, {});
			Check(orb.smokeDensity == 0.0f && Drawing::GetSkinDistance(orb, {}) > 15.0f, "camera: never inside an attack");
			auto inside = MakeOrb({}, 60.0f, 200.0f, 3.0f);
			Drawing::ThinNearCamera(inside, {});
			Check(inside.capsules[0].radius == 0.0f && inside.smokeDensity == 0.0f && Drawing::IsUsable(inside), "camera: an attack on the camera itself is not seen");
			auto far = MakeOrb({ 500.0f, 0.0f, 0.0f }, 60.0f, 200.0f, 3.0f);
			Drawing::ThinNearCamera(far, {});
			Check(far.capsules[0].radius == 60.0f && far.smokeDensity == 0.2f, "camera: a distant attack is untouched");
		}
		{
			auto sun = Shapes::Sun({ 90.0f, 0.0f, 0.0f }, 1.0f, 0.0f);
			Drawing::KeepAway(sun, {}, Drawing::kSunDistance);
			Check(Near(Start(sun.capsules[0]).x, 200.0f) && Near(sun.glows[0].position[0], 200.0f) && Near(sun.glows[0].position[2], 74.0f), "sun: drawn 200 away, its glow with it");
			auto on = Shapes::Sun({}, 1.0f, 0.0f);
			Drawing::KeepAway(on, {}, Drawing::kSunDistance);
			Check(Near(Length(Drawing::GetCenter(on)), 200.0f), "sun: also when it is exactly on the player");
		}
		{
			auto broken = MakeOrb({}, 10.0f, 100.0f, 1.0f);
			broken.capsules[0].end[1] = std::numeric_limits<float>::quiet_NaN();
			auto negative = MakeOrb({}, 10.0f, 100.0f, -1.0f);
			Check(!Drawing::IsUsable({}) && !Drawing::IsUsable(broken) && !Drawing::IsUsable(negative), "shapes: empty, broken and negative ones are left out");
		}
	}

	void TestTracks()
	{
		Drawing::SightTracks tracks;
		tracks.BeginFrame();
		tracks.Find(Priority::kAttack, {}).air = 0.4f;
		tracks.Find(Priority::kAttack, { 500.0f, 0.0f, 0.0f }).air = 0.8f;
		tracks.EndFrame();
		tracks.BeginFrame();
		Check(Near(tracks.Find(Priority::kAttack, { 470.0f, 0.0f, 0.0f }).air, 0.8f), "tracks: a moving attack is recognised, whatever the order");
		Check(tracks.Find(Priority::kGloom, {}).isNew, "tracks: another kind is another shape");
		const auto& first = tracks.Find(Priority::kAttack, { 40.0f, 0.0f, 0.0f });
		Check(!first.isNew && Near(first.air, 0.4f), "tracks: the other one keeps its own");
		Check(tracks.Find(Priority::kAttack, { 41.0f, 0.0f, 0.0f }).isNew, "tracks: one shape is not matched twice");
		tracks.EndFrame();
		Check(tracks.GetCount() == 4, "tracks: all are remembered");
		tracks.BeginFrame();
		tracks.EndFrame();
		Check(tracks.GetCount() == 0, "tracks: what is gone is forgotten");
	}

	void TestExchange()
	{
		Frame frame;
		frame.shapes.push_back(Shapes::Gloom({}, { 0.0f, 0.0f, 100.0f }, 1.0f));
		frame.looks.push_back({ .actor = 0x1234, .feedings = 2 });
		frame.ringWearer = 0x14;
		Publish(std::move(frame));
		const auto first = Take();
		const auto second = Take();
		Check(first.shapes.size() == 1 && second.looks.size() == 1 && second.looks[0].actor == 0x1234 && second.ringWearer == 0x14, "exchange: the newest description stays until the next");
		Clear();
		Check(Take().shapes.empty() && Take().looks.empty() && Take().ringWearer == 0, "exchange: nothing is left after a reset");
	}

	void TestRules()
	{
		using namespace Rules;
		Cooldowns waits;
		Check(waits.Try(1, 0.0, 8.0f) && !waits.Try(1, 7.9, 8.0f) && waits.Try(2, 7.9, 8.0f) && waits.Try(1, 8.0, 8.0f), "rules: each target has its own wait");
		Check(Near(waits.GetRemaining(1, 10.0, 8.0f), 6.0f) && waits.GetRemaining(9, 0.0, 8.0f) == 0.0f, "rules: what is left of a wait");
		waits.Prune(15.95, 8.0f);
		Check(waits.GetRemaining(2, 15.0, 8.0f) == 0.0f && waits.GetRemaining(1, 15.0, 8.0f) > 0.0f, "rules: only waits that are over are forgotten");

		Check(Near(GetDiveScale(0), 1.0f) && Near(GetDiveScale(3), 1.75f) && Near(GetDiveScale(9), 1.75f), "rules: a fed Mote's dive");
		Check(Near(GetCollapseDamage(false, 0), 8.0f) && Near(GetCollapseDamage(false, 3), 23.0f) && Near(GetCollapseDamage(true, 0), 20.0f) && Near(GetCollapseDamage(true, 3), 50.0f), "rules: Collapse");
		Check(Feed(0, false) == 1 && Feed(0, true) == 2 && Feed(2, true) == 3 && Feed(3, false) == 3, "rules: feeding, two steps for a light, three at most");
		Check(Near(GetDevourHeal(0), 0.15f, 0.001f) && Near(GetDevourHeal(3), 0.24f, 0.001f), "rules: Devour");
		Check(Near(GetSunShare(0.0f), 1.0f) && Near(GetSunShare(175.0f), 0.625f) && Near(GetSunShare(350.0f), 0.25f) && GetSunShare(351.0f) == 0.0f, "rules: Fallen Sun by distance");
		Check(GetNight(0.8f, 0) == 0.0f && GetNight(0.8f, 1) == 0.8f && Near(GetNight(0.8f, 2), 0.9f, 1e-4f) && GetNight(0.9f, 6) == 1.0f, "rules: every further Husk deepens the night, up to full");
		Check(MoveNight(0.0f, 1.0f, 1.25f) == 0.5f && MoveNight(1.0f, 0.0f, 2.5f) == 0.5f && MoveNight(0.1f, 0.0f, 9.0f) == 0.0f, "rules: the night falls in 2.5 seconds and lifts in 5");
		Check(GetSunBonus(25.0f) == 12.5f && GetSunBonus(2.0f) == kSunLeast, "rules: sunlight hurts them half as much again, and never little");
		Check(GetBurnt(kBurnTime) == 1.0f && GetBurnt(1.0f) == 1.0f && GetBurnt(0.5f) == 0.5f && GetBurnt(0.0f) == 0.0f, "rules: a Husk's darkness is gone at once and grows back in the last second");
		Check(MoveNight(1.0f, 1.0f, 0.15f, true) == 0.5f && MoveNight(0.2f, 1.0f, 1.0f, true) == 0.0f, "rules: sunlight tears the night open in a third of a second");
		Check(GetDaylight(12.0f) == 1.0f && GetDaylight(0.0f) == 0.0f && GetDaylight(23.5f) == 0.0f && GetDaylight(6.0f) == 0.5f && GetDaylight(20.0f) == 0.5f, "rules: day and night by the hour");
		Check(GetDuePassage(0.7f, 0) == 0 && GetDuePassage(0.66f, 0) == 2 && GetDuePassage(0.5f, 2) == 0 && GetDuePassage(0.3f, 2) == 6 && GetDuePassage(0.1f, 0) == 6 && GetDuePassage(0.1f, 6) == 0, "rules: Black Passage at two thirds and one third");
		Check(HasLanded(2, 3) && HasLanded(2, 5) && !HasLanded(3, 5) && !HasLanded(2, 2) && !HasLanded(8, 10) && !HasLanded(2, 0), "rules: the moment a blow lands");
		Check(Envelope(-1.0f, 1.0f, 1.0f, 5.0f) == 0.0f && Near(Envelope(2.5f, 1.0f, 1.0f, 5.0f), 1.0f) && Envelope(5.0f, 1.0f, 1.0f, 5.0f) == 0.0f, "rules: growing and fading");

		Check(Near(GetEclipseShare(0.0f, kEclipseGathered), kEclipseGathered) && Near(GetEclipseShare(0.15f, kEclipseGathered), 1.0f) && GetEclipseShare(0.0f, 0.0f) == 0.0f, "rules: an Eclipse goes on from the darkness of its wind-up");
		bool rises = true;
		for (float age = 0.0f; age < 0.15f; age += 0.01f)
			rises &= GetEclipseShare(age, kEclipseGathered) <= GetEclipseShare(age + 0.01f, kEclipseGathered);
		Check(rises && Near(GetEclipseShare(2.0f, kEclipseGathered), 1.0f) && GetEclipseShare(3.99f, kEclipseGathered) < 0.01f && GetEclipseShare(kEclipseTime, kEclipseGathered) == 0.0f, "rules: an Eclipse darkens, stays and ends");
		constexpr std::uint32_t bits[]{ kSunUsed, kPassageFirst, kPassageSecond, kDeathHandled, kBuried, kDevoured, kOwesEmber };
		std::uint32_t           all = 0;
		for (const auto bit : bits)
			all += bit;
		Check(all == 127, "rules: every state has a bit of its own");

		MaidenPlan       plan;
		MaidenPlan::View view{ 1.0f, false, true, true };
		plan.EnterCombat(100.0, true);
		Check(plan.Choose(101.0, view) == Special::kNone && plan.Choose(102.0, view) == Special::kEclipse, "Maiden: first she puts out the light");
		plan.Fired(Special::kEclipse, 103.0);
		view.healthShare = 0.4f;
		Check(plan.Choose(104.0, view) == Special::kDevour, "Maiden: the sun waits after an Eclipse, a Mote does not");
		plan.Fired(Special::kDevour, 105.0);
		Check(plan.Choose(108.0, view) == Special::kNone && plan.Choose(109.0, view) == Special::kFallenSun, "Maiden: six seconds between Eclipse and Fallen Sun");
		plan.Fired(Special::kFallenSun, 130.0);
		view.sunUsed = true;
		view.hasMote = false;
		Check(plan.Choose(133.0, view) == Special::kNone && plan.Choose(136.0, view) == Special::kEclipse, "Maiden: and between Fallen Sun and Eclipse");
		view.hasMote = true;
		Check(plan.Choose(136.0, view) == Special::kDevour, "Maiden: hunger comes before Eclipse");
		plan.Fired(Special::kDevour, 136.0);
		Check(plan.GetDevours() == 2 && plan.Choose(160.0, view) == Special::kEclipse, "Maiden: two Motes a fight at most");
	}
}

int main()
{
	TestRules();
	TestSerpent();
	TestAttacks();
	TestAttached();
	TestPool();
	TestWarning();
	TestMote();
	TestPlaces();
	TestScreen();
	TestTracks();
	TestExchange();
	std::printf("%d failed\n", failures);
	return failures ? 1 : 0;
}
