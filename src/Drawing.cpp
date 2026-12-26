#include "Drawing.h"

#include <algorithm>
#include <limits>
#include <numeric>

namespace Terrors::Drawing
{
	using namespace Visuals;

	namespace
	{
		constexpr float kDisplayGamma = 1.6f;    // Dark Light: brightness = exp(-darkness / 1.6)
		constexpr float kAirDarkness = 0.187f;   // Dark Light: the most the air of a body adds, as a share of its strength
		constexpr float kMaxRadiusShare = 0.35f; // Of the distance to the camera: 20 degrees to each side
		constexpr float kMaxTrackDistance = 200.0f;

		Point ToPoint(const float (&a_position)[3])
		{
			return { a_position[0], a_position[1], a_position[2] };
		}

		std::span<const DarkLightAPI::Capsule> GetCapsules(const Shape& a_shape)
		{
			return std::span(a_shape.capsules).first(std::min<std::size_t>(a_shape.capsuleCount, a_shape.capsules.size()));
		}

		float GetAxisDistance(const DarkLightAPI::Capsule& a_capsule, const Point& a_point)
		{
			const Point start = ToPoint(a_capsule.start);
			const Point axis = ToPoint(a_capsule.end) - start;
			const float lengthSquared = Dot(axis, axis);
			const float share = lengthSquared > 1e-6f ? std::clamp(Dot(a_point - start, axis) / lengthSquared, 0.0f, 1.0f) : 0.0f;
			return Length(a_point - (start + axis * share));
		}

		bool IsAttack(Claim a_claim)
		{
			return a_claim == Claim::kSun || a_claim == Claim::kAttack;
		}
	}

	float Smoothstep(float a_start, float a_end, float a_value)
	{
		const float share = std::clamp((a_value - a_start) / (a_end - a_start), 0.0f, 1.0f);
		return share * share * (3.0f - 2.0f * share);
	}

	std::vector<std::size_t> SharePlaces(std::span<const Request> a_requests, std::size_t a_places)
	{
		std::vector<std::size_t> order(a_requests.size());
		std::iota(order.begin(), order.end(), std::size_t{ 0 });
		std::ranges::stable_sort(order, [&](std::size_t a_first, std::size_t a_second) {
			const auto& first = a_requests[a_first];
			const auto& second = a_requests[a_second];
			if (first.claim != second.claim)
				return first.claim < second.claim;
			if (first.inSight != second.inSight)
				return first.inSight;
			return first.distance < second.distance;
		});
		std::uint32_t attacks = 0;
		std::erase_if(order, [&](std::size_t a_index) { return IsAttack(a_requests[a_index].claim) && ++attacks > kMaxAttacks; });
		if (order.size() > a_places)
			order.resize(a_places);
		return order;
	}

	Point GetCenter(const Shape& a_shape)
	{
		if (a_shape.capsuleCount == 0)
			return {};
		constexpr float kUnbounded = std::numeric_limits<float>::max();
		Point           low{ kUnbounded, kUnbounded, kUnbounded };
		Point           high{ -kUnbounded, -kUnbounded, -kUnbounded };
		for (const auto& capsule : GetCapsules(a_shape)) {
			for (const auto& point : { ToPoint(capsule.start), ToPoint(capsule.end) }) {
				low = { std::min(low.x, point.x - capsule.radius), std::min(low.y, point.y - capsule.radius), std::min(low.z, point.z - capsule.radius) };
				high = { std::max(high.x, point.x + capsule.radius), std::max(high.y, point.y + capsule.radius), std::max(high.z, point.z + capsule.radius) };
			}
		}
		return Lerp(low, high, 0.5f);
	}

	float GetSkinDistance(const Shape& a_shape, const Point& a_point)
	{
		float nearest = std::numeric_limits<float>::max();
		for (const auto& capsule : GetCapsules(a_shape))
			nearest = std::min(nearest, GetAxisDistance(capsule, a_point) - capsule.radius);
		return nearest;
	}

	bool IsUsable(const Shape& a_shape)
	{
		if (a_shape.capsuleCount == 0 || a_shape.capsuleCount > a_shape.capsules.size())
			return false;
		const auto isPoint = [](const float (&a_position)[3]) { return std::ranges::all_of(a_position, [](float a_value) { return std::isfinite(a_value); }); };
		const auto isAmount = [](float a_value) { return std::isfinite(a_value) && a_value >= 0.0f; };
		return std::ranges::all_of(GetCapsules(a_shape), [&](const auto& a_capsule) { return isPoint(a_capsule.start) && isPoint(a_capsule.end) && isAmount(a_capsule.radius); }) &&
		       std::ranges::all_of(a_shape.glows, [&](const auto& a_glow) { return isPoint(a_glow.position) && isAmount(a_glow.brightness); }) &&
		       std::ranges::all_of(a_shape.glowColor, isAmount) &&
		       isAmount(a_shape.reach) && isAmount(a_shape.strength) && isAmount(a_shape.air) && isAmount(a_shape.smokeReach) && isAmount(a_shape.smokeDensity) &&
		       isAmount(a_shape.glowRadius) && isAmount(a_shape.glowHalo);
	}

	void ShrinkNearCamera(Shape& a_shape, const Point& a_eye)
	{
		for (auto& capsule : std::span(a_shape.capsules).first(a_shape.capsuleCount))
			capsule.radius = std::min(capsule.radius, GetAxisDistance(capsule, a_eye) * kMaxRadiusShare);
	}

	void ThinNearCamera(Shape& a_shape, const Point& a_eye)
	{
		constexpr float kThinStart = 10.0f;
		constexpr float kThinEnd = 120.0f;
		a_shape.smokeDensity *= Smoothstep(kThinStart, kThinEnd, GetSkinDistance(a_shape, a_eye));
		ShrinkNearCamera(a_shape, a_eye);
	}

	void KeepAway(Shape& a_shape, const Point& a_from, float a_distance)
	{
		const Point offset = GetCenter(a_shape) - a_from;
		const float distance = Length(offset);
		if (a_shape.capsuleCount == 0 || distance >= a_distance)
			return;
		const Point shift = Normalize(offset, { 0.0f, 0.0f, 1.0f }) * a_distance - offset;
		const auto  move = [&](float (&a_position)[3]) {
			a_position[0] += shift.x;
			a_position[1] += shift.y;
			a_position[2] += shift.z;
		};
		for (auto& capsule : std::span(a_shape.capsules).first(a_shape.capsuleCount)) {
			move(capsule.start);
			move(capsule.end);
		}
		for (auto& glow : a_shape.glows)
			move(glow.position);
	}

	float GetDarkness(std::span<const Shape> a_shapes, const Point& a_point)
	{
		float sum = 0.0f;
		for (const auto& shape : a_shapes) {
			const float distance = std::max(GetSkinDistance(shape, a_point), 0.0f);
			if (distance >= shape.reach)
				continue;
			const float share = distance / shape.reach;
			const float falloff = (1.0f - share * share) * (1.0f - share * share);
			sum += std::pow(shape.strength * (falloff + kAirDarkness * std::min(shape.air, 1.0f)), 4.0f);
		}
		return std::pow(sum, 0.25f);
	}

	void KeepBrightness(std::span<Shape> a_shapes, std::span<const Point> a_points)
	{
		const float limit = -std::log(kMinBrightness) * kDisplayGamma;
		float       darkest = 0.0f;
		for (const auto& point : a_points)
			darkest = std::max(darkest, GetDarkness(a_shapes, point));
		if (darkest <= limit)
			return;
		for (auto& shape : a_shapes)
			shape.strength *= limit / darkest;
	}

	std::uint32_t PlaceMote(const Point& a_center, float a_radius, std::uint32_t a_feedings, float a_time, const Point* a_tetherEnd, std::span<DarkLightAPI::Capsule> a_capsules)
	{
		constexpr std::uint32_t kTetherParts = 5;
		if (a_capsules.empty() || a_radius <= 0.0f)
			return 0;
		std::uint32_t count = 0;
		a_capsules[count++] = MakeCapsule(a_center, a_center, a_radius);

		const std::uint32_t reserved = a_tetherEnd ? kTetherParts : 0;
		const std::uint32_t room = static_cast<std::uint32_t>(a_capsules.size()) - 1;
		const std::uint32_t tendrils = std::min(3 + 2 * std::min(a_feedings, 3u), room > reserved ? room - reserved : 0u);
		for (std::uint32_t i = 0; i < tendrils; ++i) {
			// The golden angle spreads any number of tendrils evenly over the orb.
			const float height = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(tendrils);
			const float angle = static_cast<float>(i) * 2.39996f + a_time * 0.8f;
			const float width = std::sqrt(1.0f - height * height);
			const float length = 1.7f + 0.4f * std::sin(a_time * 2.3f + static_cast<float>(i) * 1.9f);
			const Point direction{ width * std::cos(angle), width * std::sin(angle), height };
			a_capsules[count++] = MakeCapsule(a_center + direction * (a_radius * 0.6f), a_center + direction * (a_radius * length), a_radius * 0.25f);
		}

		if (a_tetherEnd && room >= kTetherParts) {
			const Point axis = *a_tetherEnd - a_center;
			const float length = Length(axis);
			const Point side = Normalize(Cross(axis, { 0.0f, 0.0f, 1.0f }), { 1.0f, 0.0f, 0.0f });
			// Dark Light looks at 32 places along a ray through the whole shape: a thinner tether would break up into grains.
			const float radius = std::max(3.0f, (length * 0.5f + 80.0f) / 32.0f);
			const auto  at = [&](std::uint32_t a_part) {
                const float share = static_cast<float>(a_part) / static_cast<float>(kTetherParts);
                const float sway = std::sin(share * 9.0f - a_time * 6.0f) * std::sin(share * 3.14159f) * std::min(length * 0.05f, 15.0f);
                return a_center + axis * share + side * sway;
			};
			for (std::uint32_t i = 0; i < kTetherParts; ++i)
				a_capsules[count++] = MakeCapsule(at(i), at(i + 1), radius);
		}
		return count;
	}

	void SightTracks::BeginFrame()
	{
		for (auto& track : tracks)
			track.used = false;
	}

	SightTracks::Track& SightTracks::Find(Priority a_priority, const Point& a_center)
	{
		Track* best = nullptr;
		float  nearest = kMaxTrackDistance;
		for (auto& track : tracks) {
			if (track.used || track.priority != a_priority)
				continue;
			if (const float distance = Length(track.center - a_center); distance < nearest) {
				nearest = distance;
				best = &track;
			}
		}
		if (!best) {
			best = &tracks.emplace_back();
			best->priority = a_priority;
		} else {
			best->isNew = false;
		}
		best->center = a_center;
		best->used = true;
		return *best;
	}

	void SightTracks::EndFrame()
	{
		std::erase_if(tracks, [](const auto& a_track) { return !a_track.used; });
	}
}
