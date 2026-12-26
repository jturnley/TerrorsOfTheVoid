#pragma once

#include "Visuals.h"

#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace Terrors::Visuals
{
	constexpr Point operator+(const Point& a, const Point& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
	constexpr Point operator-(const Point& a, const Point& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	constexpr Point operator*(const Point& a, float a_scale) { return { a.x * a_scale, a.y * a_scale, a.z * a_scale }; }
	constexpr float Dot(const Point& a, const Point& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	constexpr Point Cross(const Point& a, const Point& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
	inline float    Length(const Point& a) { return std::sqrt(Dot(a, a)); }
	inline Point    Normalize(const Point& a, const Point& a_fallback)
	{
		const float length = Length(a);
		return length > 1e-3f ? a * (1.0f / length) : a_fallback;
	}
	constexpr Point Lerp(const Point& a, const Point& b, float a_share) { return a + (b - a) * a_share; }
	constexpr DarkLightAPI::Capsule MakeCapsule(const Point& a_start, const Point& a_end, float a_radius)
	{
		return { { a_start.x, a_start.y, a_start.z }, a_radius, { a_end.x, a_end.y, a_end.z }, 0.0f };
	}
}

// The rules of the drawing that need no game: who gets a place, and what keeps the player's screen readable. Tested offline.
namespace Terrors::Drawing
{
	using Visuals::Point;
	using Visuals::Shape;

	inline constexpr std::uint32_t        kMaxAttacks = 3;  // Of the 8 places, Fallen Sun included
	inline constexpr float                kMinBrightness = 0.15f;
	inline constexpr float                kSunDistance = 200.0f;
	inline constexpr float                kRingDimming = 0.2f;  // What a wearer of either ring still sees of the dimming
	inline constexpr std::array<float, 3> kEmberColor{ 1.0f, 0.4f, 0.12f };

	float Smoothstep(float a_start, float a_end, float a_value);

	/** @brief Who asks for one of the places, the most important first. */
	enum class Claim : std::uint8_t
	{
		kWearer,
		kLantern,
		kSun,
		kAttack,
		kCreature,
		kWeapon,
		kGloom
	};

	struct Request
	{
		Claim claim = Claim::kCreature;
		bool  inSight = true;
		float distance = 0.0f;
	};

	/** @brief The requests that get a place, by index, the most important first. */
	std::vector<std::size_t> SharePlaces(std::span<const Request> a_requests, std::size_t a_places = DarkLightAPI::kMaxBodies);

	/** @brief The middle of the box around a shape. */
	Point GetCenter(const Shape& a_shape);
	/** @brief From a point to the shape's skin; negative inside. */
	float GetSkinDistance(const Shape& a_shape, const Point& a_point);
	/** @brief False for a shape Dark Light would refuse, which must not spoil the sums over all shapes either. */
	bool IsUsable(const Shape& a_shape);

	/** @brief Keeps capsules from filling the view of a camera near them. */
	void ShrinkNearCamera(Shape& a_shape, const Point& a_eye);
	/** @brief The same for an attack, whose smoke thins out as well. */
	void ThinNearCamera(Shape& a_shape, const Point& a_eye);
	/** @brief Moves a shape straight away from a point until it is a_distance from it. */
	void KeepAway(Shape& a_shape, const Point& a_from, float a_distance);

	/** @brief Light absorbed at a point by all shapes together, the way Dark Light adds them up, for a surface that faces them. */
	float GetDarkness(std::span<const Shape> a_shapes, const Point& a_point);
	/** @brief Weakens all shapes alike until a_points keep at least kMinBrightness. */
	void KeepBrightness(std::span<Shape> a_shapes, std::span<const Point> a_points);

	/** @brief A Mote: the orb, 3 to 9 short tendrils, and the tether to the Maiden who devours it. Returns how many capsules. */
	std::uint32_t PlaceMote(const Point& a_center, float a_radius, std::uint32_t a_feedings, float a_time, const Point* a_tetherEnd, std::span<DarkLightAPI::Capsule> a_capsules);

	/** @brief Shapes have no identity, so what is known of their sight is carried from frame to frame by place and priority. */
	class SightTracks
	{
	public:
		struct Track
		{
			Point             center;
			Visuals::Priority priority = Visuals::Priority::kAttack;
			float             air = 0.0f;
			float             timer = 0.0f;
			bool              inSight = false;
			bool              isNew = true;
			bool              used = true;
		};

		void BeginFrame();
		/** @brief The reference is valid until the next call. */
		Track& Find(Visuals::Priority a_priority, const Point& a_center);
		void   EndFrame();
		void   Clear() { tracks.clear(); }
		std::size_t GetCount() const { return tracks.size(); }

	private:
		std::vector<Track> tracks;
	};
}
