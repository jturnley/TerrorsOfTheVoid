#include "Creatures.h"

#include "Attacks.Rules.h"
#include "Drawing.h"
#include "FormIDs.h"
#include "Gameplay.h"
#include "Settings.h"
#include "Shapes.h"

namespace Terrors::Creatures
{
	namespace
	{
		using Drawing::Claim;
		using Visuals::ActorLook;
		using Visuals::MakeCapsule;
		using Visuals::Point;
		using Visuals::Shape;

		constexpr float kMaxDistance = 5000.0f;
		constexpr float kSightInterval = 0.2f;
		constexpr float kAirFadeTime = 0.5f;
		constexpr float kWeaponInterval = 1.0f;
		constexpr float kReferenceHeight = 128.0f;
		constexpr float kEyeFadeStart = -0.15f;
		constexpr float kEyeFadeEnd = 0.25f;
		constexpr float kEyeRadius = 0.8f;
		constexpr float kEyeHalo = 0.0f;           // Sharp points, no haze around them
		constexpr float kHuskThickness = 24.0f;    // Of its body, along a look through the middle
		// A creature that has a place keeps it until another is clearly nearer, or two at the same distance would flicker.
		constexpr float kHeldPlace = 0.85f;

		constexpr std::array<float, 3> kColdEyes{ 0.75f, 0.92f, 1.0f };
		constexpr std::array<float, 3> kPoisonEyes{ 0.45f, 1.0f, 0.15f };

		struct BoneSegment
		{
			const char* start;
			const char* end;
			float       radius;
			float       extrude;
		};

		constexpr std::array<BoneSegment, 11> kHumanoidSegments{ {
			{ "NPC Pelvis [Pelv]", "NPC Spine2 [Spn2]", 11.0f, 0.0f },
			{ "NPC Spine2 [Spn2]", "NPC Neck [Neck]", 12.0f, 0.0f },
			{ "NPC Head [Head]", "NPC Neck [Neck]", 7.5f, 7.0f },
			{ "NPC L UpperArm [LUar]", "NPC L Forearm [LLar]", 4.5f, 0.0f },
			{ "NPC L Forearm [LLar]", "NPC L Hand [LHnd]", 3.5f, 0.0f },
			{ "NPC R UpperArm [RUar]", "NPC R Forearm [RLar]", 4.5f, 0.0f },
			{ "NPC R Forearm [RLar]", "NPC R Hand [RHnd]", 3.5f, 0.0f },
			{ "NPC L Thigh [LThg]", "NPC L Calf [LClf]", 6.5f, 0.0f },
			{ "NPC L Calf [LClf]", "NPC L Foot [LLft ]", 4.5f, 0.0f },
			{ "NPC R Thigh [RThg]", "NPC R Calf [RClf]", 6.5f, 0.0f },
			{ "NPC R Calf [RClf]", "NPC R Foot [Rft ]", 4.5f, 0.0f },
		} };
		constexpr auto kArmSegments = std::span(kHumanoidSegments).subspan<3, 4>();
		// Draugr skeletons spell the left foot [LLft ], the player's [Lft ].
		constexpr const char* kDraugrLeftFoot = "NPC L Foot [LLft ]";
		constexpr const char* kHumanLeftFoot = "NPC L Foot [Lft ]";

		constexpr std::array<BoneSegment, 12> kWispmotherSegments{ {
			{ "Wisp Pelvis", "Wisp Spine3", 8.0f, 0.0f },
			{ "Wisp Spine3", "Wisp Neck", 8.0f, 0.0f },
			{ "Wisp Head", "Wisp Neck", 6.5f, 6.0f },
			{ "Wisp L Upperarm", "Wisp L Forearm", 3.5f, 0.0f },
			{ "Wisp L Forearm", "Wisp L Finger1 3", 2.5f, 0.0f },
			{ "Wisp R Upperarm", "Wisp R Forearm", 3.5f, 0.0f },
			{ "Wisp R Forearm", "Wisp R Finger1 3", 2.5f, 0.0f },
			{ "Wisp Pelvis", "Wisp L Leg Wrap2", 9.0f, 0.0f },
			{ "Wisp L Leg Wrap2", "Wisp L Leg Wrap4", 6.0f, 0.0f },
			{ "Wisp Pelvis", "Wisp R Leg Wrap2", 9.0f, 0.0f },
			{ "Wisp R Leg Wrap2", "Wisp R Leg Wrap4", 6.0f, 0.0f },
			{ "Wisp Torso Wrap1", "Wisp Torso Wrap4", 5.0f, 0.0f },
		} };

		constexpr float                      kMoteRadius = 12.0f;
		constexpr std::array<BoneSegment, 1> kMoteSegments{ { { "Witchlight Body", "Witchlight Body", kMoteRadius, 0.0f } } };

		struct Anatomy
		{
			std::span<const BoneSegment> segments;
			const char*                  head;
			std::array<RE::NiPoint3, 2>  eyes;  // In the head bone's own axes
		};

		const Anatomy& GetAnatomy(Kind a_kind)
		{
			static const Anatomy husk{ kHumanoidSegments, "NPC Head [Head]", { RE::NiPoint3{ -2.6f, 7.3f, 3.4f }, RE::NiPoint3{ 2.6f, 7.3f, 3.4f } } };
			// Her head bone lies on its side: x is up, y forward, z to her left.
			static const Anatomy maiden{ kWispmotherSegments, "Wisp Head", { RE::NiPoint3{ 4.0f, 7.4f, -2.7f }, RE::NiPoint3{ 4.0f, 7.4f, 2.7f } } };
			static const Anatomy mote{ kMoteSegments, "Witchlight Body", {} };
			return a_kind == Kind::kMaiden ? maiden : a_kind == Kind::kMote ? mote : husk;
		}

		/** @brief Light absorbed at the skin, from the drawing plan. */
		float GetStrength(Tier a_tier)
		{
			switch (a_tier) {
			case Tier::kHusk:
				return 1.5f;
			case Tier::kShadow:
				return 1.75f;
			default:
				return 2.0f;
			}
		}

		enum class Enchantment : std::uint8_t
		{
			kNone,
			kCold,
			kPoison
		};

		/** @brief How much of a creature's own model shows. */
		enum class Model : std::uint8_t
		{
			kShown,
			kWeapons,  // Only what a Husk carries, in pure black
			kBlack,    // The Maiden's lit meshes, in pure black
			kHidden
		};

		struct Shroud
		{
			RE::NiPointer<RE::NiAVObject>                                                    root;
			std::array<RE::NiPointer<RE::NiAVObject>, DarkLightAPI::kMaxCapsulesPerBody * 2> bones;
			RE::NiPointer<RE::NiAVObject>                                                    head;
			std::vector<RE::NiPointer<RE::NiAVObject>>                                       hidden;  // Meshes and lights
			Kind                                                                             kind = Kind::kNone;
			Model                                                                            model = Model::kShown;
			Enchantment                                                                      enchantment = Enchantment::kNone;
			std::string                                                                      name;
			std::uint16_t                                                                    level = 0;
			float                                                                            weaponTimer = 0.0f;
			float                                                                            airDarkness = 0.0f;
			float                                                                            sightTimer = 0.0f;
			bool                                                                             inSight = false;
			std::uint32_t                                                                    frame = 0;
			bool                                                                             active = false;
		};

		struct Candidate
		{
			RE::NiPointer<RE::Actor> actor;
			Shroud*                  shroud;  // Entries of an unordered_map stay where they are
			Tier                     tier;
			ActorLook                look;
		};

		struct Item
		{
			Shape      shape;
			Candidate* creature = nullptr;
		};

		std::unordered_map<RE::FormID, Shroud>     shrouds;
		Shroud                                     wearer;       // The ring's, on the player's own body
		Shroud                                     wearerArms;   // The same in first person
		Drawing::SightTracks                       shapeSight;
		std::vector<RE::NiPointer<RE::NiAVObject>> pendingRelease;
		std::uint32_t                              currentFrame = 0;
		float                                      time = 0.0f;
		const DarkLightAPI::Interface*             darkLight = nullptr;
		std::atomic<bool>                          connected = false;
		std::atomic<bool>                          drawing = false;  // Between a collect and the next stop, while enabled
		std::mutex                                 drawnLock;
		std::vector<Drawn>                         drawn;

		Point ToPoint(const RE::NiPoint3& a_point)
		{
			return { a_point.x, a_point.y, a_point.z };
		}

		RE::NiPoint3 ToNiPoint(const Point& a_point)
		{
			return { a_point.x, a_point.y, a_point.z };
		}

		float Clean(float a_value, float a_default, float a_max)
		{
			return std::isfinite(a_value) ? std::clamp(a_value, 0.0f, a_max) : a_default;
		}

		// ---- Sight

		/** @brief Ray hits without the player's own collision, which surrounds a first-person camera. */
		class OccluderCollector : public RE::hkpClosestRayHitCollector
		{
		public:
			void AddRayHit(const RE::hkpCdBody& a_body, const RE::hkpShapeRayCastCollectorOutput& a_hit) override
			{
				const RE::hkpCdBody* body = std::addressof(a_body);
				while (body->parent)
					body = body->parent;
				if (RE::TESHavokUtilities::FindCollidableRef(*static_cast<const RE::hkpCollidable*>(body)) == RE::PlayerCharacter::GetSingleton())
					return;
				RE::hkpClosestRayHitCollector::AddRayHit(a_body, a_hit);
			}
		};

		RE::bhkWorld* GetWorld(const RE::TESObjectREFR* a_ref)
		{
			auto* cell = a_ref ? a_ref->GetParentCell() : nullptr;
			return cell ? cell->GetbhkWorld() : nullptr;
		}

		/** @brief True when one of the points can be seen. Actors in the way hide nothing: they are smaller than the darkness. */
		bool IsAnyVisible(RE::bhkWorld* a_world, const RE::NiPoint3& a_eye, std::span<const RE::NiPoint3> a_points)
		{
			if (!a_world)
				return false;
			const float     scale = RE::bhkWorld::GetWorldScale();
			RE::bhkPickData pick{};
			pick.rayInput.from = a_eye * scale;
			pick.rayInput.enableShapeCollectionFilter = false;
			pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
			OccluderCollector collector;
			pick.closestRayHitCollector = &collector;
			for (const auto& point : a_points) {
				collector.Reset();
				pick.rayOutput.Reset();
				pick.rayInput.to = point * scale;
				if (!a_world->PickObject(pick))
					return true;
				const auto* collidable = pick.rayOutput.rootCollidable;
				const auto* ref = collidable ? RE::TESHavokUtilities::FindCollidableRef(*collidable) : nullptr;
				if (!collidable || (ref && ref->Is(RE::FormType::ActorCharacter)))
					return true;
			}
			return false;
		}

		bool IsVisible(RE::Actor& a_actor, const ActorLook& a_look, const RE::NiPoint3& a_eye)
		{
			if (a_look.isPool) {
				const std::array points{ ToNiPoint(a_look.poolCenter) + RE::NiPoint3{ 0.0f, 0.0f, 10.0f } };
				return IsAnyVisible(GetWorld(&a_actor), a_eye, points);
			}
			using Location = RE::ACTOR_LOS_LOCATION;
			const std::array points{ a_actor.CalculateLOSLocation(Location::kEye), a_actor.CalculateLOSLocation(Location::kHead),
				a_actor.CalculateLOSLocation(Location::kTorso), a_actor.CalculateLOSLocation(Location::kFeet) };
			return IsAnyVisible(GetWorld(&a_actor), a_eye, points);
		}

		void UpdateSight(Shroud& a_shroud, RE::Actor& a_actor, const ActorLook& a_look, const RE::NiPoint3& a_eye, float a_frameTime)
		{
			a_shroud.sightTimer -= a_frameTime;
			if (a_shroud.sightTimer <= 0.0f) {
				a_shroud.sightTimer = kSightInterval;
				a_shroud.inSight = IsVisible(a_actor, a_look, a_eye);
			}
			const float step = a_frameTime / kAirFadeTime;
			a_shroud.airDarkness = std::clamp(a_shroud.airDarkness + (a_shroud.inSight ? step : -step), 0.0f, 1.0f);
		}

		/** @brief Fades the air around an attack that is behind a wall. Returns whether it is in sight. */
		bool FadeAir(Shape& a_shape, const RE::NiPoint3& a_eye, float a_frameTime)
		{
			const Point center = Drawing::GetCenter(a_shape);
			auto&       track = shapeSight.Find(a_shape.priority, center);
			track.timer -= a_frameTime;
			if (track.isNew || track.timer <= 0.0f) {
				track.timer = kSightInterval;
				const auto&      first = a_shape.capsules[0];
				const auto&      last = a_shape.capsules[a_shape.capsuleCount - 1];
				const std::array points{ ToNiPoint(center), RE::NiPoint3{ first.start[0], first.start[1], first.start[2] }, RE::NiPoint3{ last.end[0], last.end[1], last.end[2] } };
				track.inSight = IsAnyVisible(GetWorld(RE::PlayerCharacter::GetSingleton()), a_eye, points);
			}
			// Most attacks are over before a fade would have begun.
			const float step = a_frameTime / kAirFadeTime;
			track.air = track.isNew ? (track.inSight ? 1.0f : 0.0f) : std::clamp(track.air + (track.inSight ? step : -step), 0.0f, 1.0f);
			a_shape.air *= track.air;
			return track.inSight;
		}

		// ---- Models

		void ShowModel(Shroud& a_shroud)
		{
			for (auto& object : a_shroud.hidden) {
				object->SetAppCulled(false);
				pendingRelease.push_back(std::move(object));
			}
			a_shroud.hidden.clear();
			a_shroud.model = Model::kShown;
		}

		void Release(Shroud& a_shroud)
		{
			ShowModel(a_shroud);
			for (auto& bone : a_shroud.bones) {
				if (bone)
					pendingRelease.push_back(std::move(bone));
			}
			if (a_shroud.head)
				pendingRelease.push_back(std::move(a_shroud.head));
			if (a_shroud.root)
				pendingRelease.push_back(std::move(a_shroud.root));
		}

		void FlushReleases()
		{
			// The last reference to an unloaded model must be dropped on the main thread.
			if (pendingRelease.empty())
				return;
			if (auto* tasks = SKSE::GetTaskInterface())
				tasks->AddTask([nodes = std::move(pendingRelease)]() mutable { nodes.clear(); });
			pendingRelease = {};
		}

		void Hide(Shroud& a_shroud, RE::NiAVObject& a_object)
		{
			if (a_object.GetAppCulled())
				return;
			a_object.SetAppCulled(true);
			if (std::ranges::none_of(a_shroud.hidden, [&](const auto& a_hidden) { return a_hidden.get() == &a_object; }))
				a_shroud.hidden.emplace_back(&a_object);
		}

		/** @brief The nodes that hold weapons, shields and quivers, in the hand or sheathed: WEAPON, SHIELD, QUIVER, WeaponBack, ... */
		bool HoldsWeapon(const RE::NiAVObject& a_object)
		{
			const char* name = a_object.name.c_str();
			return name && (_strnicmp(name, "Weapon", 6) == 0 || _stricmp(name, "SHIELD") == 0 || _stricmp(name, "QUIVER") == 0);
		}

		void ApplyModel(Shroud& a_shroud, RE::NiAVObject* a_object, bool a_canBlacken, bool a_isWeapon)
		{
			if (!a_object)
				return;
			if (auto* geometry = a_object->AsGeometry()) {
				const bool isLit = geometry->lightingShaderProp_cast() != nullptr;
				if ((a_shroud.model == Model::kBlack && isLit) || (a_shroud.model == Model::kWeapons && a_isWeapon)) {
					// The textures of our records are black already; this takes the last reflections away.
					if (isLit && a_canBlacken)
						darkLight->BlackenMesh(geometry);
				} else {
					Hide(a_shroud, *geometry);
				}
			} else if (auto* node = a_object->AsNode()) {
				const bool isWeapon = a_isWeapon || HoldsWeapon(*node);
				for (const auto& child : node->GetChildren())
					ApplyModel(a_shroud, child.get(), a_canBlacken, isWeapon);
			} else if (netimmerse_cast<RE::NiLight*>(a_object)) {
				Hide(a_shroud, *a_object);  // Darkness gives no light
			}
		}

		void SetModel(Shroud& a_shroud, Model a_model, bool a_canBlacken)
		{
			if (a_shroud.model != a_model)
				ShowModel(a_shroud);
			a_shroud.model = a_model;
			if (a_model != Model::kShown)
				ApplyModel(a_shroud, a_shroud.root.get(), a_canBlacken, false);
		}

		// ---- Bodies

		void FindBones(Shroud& a_shroud, RE::NiAVObject& a_root, std::span<const BoneSegment> a_segments, const char* a_head)
		{
			a_shroud.root.reset(&a_root);
			a_shroud.head.reset(a_head ? a_root.GetObjectByName(a_head) : nullptr);
			for (std::size_t i = 0; i < a_segments.size(); ++i) {
				const auto& segment = a_segments[i];
				a_shroud.bones[i * 2].reset(a_root.GetObjectByName(segment.start));
				auto* end = a_root.GetObjectByName(segment.end);
				if (!end && std::strcmp(segment.end, kDraugrLeftFoot) == 0)
					end = a_root.GetObjectByName(kHumanLeftFoot);
				a_shroud.bones[i * 2 + 1].reset(end);
			}
		}

		/** @brief Places capsules on the bones, after those the shape has. A segment whose bones are missing is left out. */
		void PlaceBones(const Shroud& a_shroud, std::span<const BoneSegment> a_segments, float a_scale, Shape& a_shape)
		{
			for (std::size_t i = 0; i < a_segments.size() && a_shape.capsuleCount < a_shape.capsules.size(); ++i) {
				const auto& segment = a_segments[i];
				const auto* startBone = a_shroud.bones[i * 2].get();
				const auto* endBone = a_shroud.bones[i * 2 + 1].get();
				if (!startBone || !endBone)
					continue;
				const RE::NiPoint3 start = startBone->world.translate;
				RE::NiPoint3       end = endBone->world.translate;
				if (segment.extrude > 0.0f) {
					const RE::NiPoint3 axis = start - end;
					const float        length = axis.Length();
					end = length > 1e-3f ? start + axis * (segment.extrude * a_scale / length) : start;
				}
				a_shape.capsules[a_shape.capsuleCount++] = MakeCapsule(ToPoint(start), ToPoint(end), segment.radius * a_scale);
			}
		}

		float GetScale(RE::Actor& a_actor)
		{
			const float height = a_actor.GetHeight();
			return std::isfinite(height) && height > 0.0f ? std::clamp(height / kReferenceHeight, 0.25f, 4.0f) : 1.0f;
		}

		/** @brief Draws a dying creature together: a Husk into the floor, a Maiden into a point at her heart. */
		void Fold(Shape& a_shape, const Point& a_center, float a_size)
		{
			const auto move = [&](float (&a_position)[3]) {
				a_position[0] = std::lerp(a_center.x, a_position[0], a_size);
				a_position[1] = std::lerp(a_center.y, a_position[1], a_size);
				a_position[2] = std::lerp(a_center.z, a_position[2], a_size);
			};
			for (auto& capsule : std::span(a_shape.capsules).first(a_shape.capsuleCount)) {
				move(capsule.start);
				move(capsule.end);
				capsule.radius *= a_size;
			}
			a_shape.strength *= a_size;
			a_shape.smokeReach *= a_size;
		}

		void SetGlowColor(Shape& a_shape, std::span<const float, 3> a_color, float a_brightness)
		{
			for (std::size_t i = 0; i < 3; ++i)
				a_shape.glowColor[i] = a_color[i] * a_brightness;
		}

		void PlaceEyes(const Shroud& a_shroud, const Settings& a_settings, float a_scale, const RE::NiPoint3& a_eye, Shape& a_shape)
		{
			const auto color = a_shroud.enchantment == Enchantment::kCold   ? std::span<const float, 3>(kColdEyes) :
			                   a_shroud.enchantment == Enchantment::kPoison ? std::span<const float, 3>(kPoisonEyes) :
			                                                                  std::span<const float, 3>(a_settings.eyeColor);
			SetGlowColor(a_shape, color, a_settings.eyeBrightness);
			a_shape.glowRadius = kEyeRadius * a_scale;
			a_shape.glowHalo = kEyeHalo;
			const auto&        head = a_shroud.head->world;
			const RE::NiPoint3 forward = head.rotate * RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			const auto&        eyes = GetAnatomy(a_shroud.kind).eyes;
			for (std::size_t i = 0; i < eyes.size(); ++i) {
				const RE::NiPoint3 position = head * eyes[i];
				RE::NiPoint3       toEye = a_eye - position;
				toEye.Unitize();
				a_shape.glows[i] = { { position.x, position.y, position.z }, Drawing::Smoothstep(kEyeFadeStart, kEyeFadeEnd, forward.Dot(toEye)) };
			}
		}

		void PlaceMote(const Shroud& a_shroud, const Settings& a_settings, const ActorLook& a_look, float a_size, bool a_isDead, Shape& a_shape)
		{
			const auto* body = a_shroud.bones[0].get();
			if (!body)
				return;
			const Point center = ToPoint(body->world.translate);
			const auto  feedings = std::min(a_look.feedings, 3u);
			const float flare = Clean(a_look.emberFlare, 0.0f, 1.0f);
			a_shape.capsuleCount = flare > 0.0f ?
			                           Shapes::Warning(center, kMoteRadius * a_size, flare, a_shape.capsules) :
			                           Drawing::PlaceMote(center, kMoteRadius * a_size, feedings, time, a_look.hasTether ? &a_look.tetherEnd : nullptr, a_shape.capsules);
			const float share = std::min(a_size, 1.0f);
			a_shape.strength *= share;
			a_shape.smokeReach *= share;

			SetGlowColor(a_shape, Drawing::kEmberColor, a_settings.eyeBrightness);
			a_shape.glowRadius = 0.6f + 0.25f * static_cast<float>(feedings) + 2.0f * flare;
			a_shape.glowHalo = 0.1f * flare;
			// A dead one shines only for the warning before its Collapse.
			const float brightness = (a_isDead ? 0.0f : 0.15f + 0.1f * static_cast<float>(feedings)) + 1.5f * flare;
			a_shape.glows[0] = { { center.x, center.y, center.z }, brightness };
		}

		Shape BuildPool(const ActorLook& a_look)
		{
			Shape       shape;
			const float size = Clean(a_look.poolSize, 0.0f, 1.0f);
			shape.reach = 200.0f;
			shape.strength = 3.0f * size;
			shape.air = 0.5f;
			shape.smokeReach = 25.0f * size;
			shape.smokeDensity = 0.15f;
			shape.capsuleCount = Shapes::Pool(a_look.poolCenter, size, shape.capsules);
			return shape;
		}

		/** @brief The body a creature shows this frame. Without capsules when there is none to show. */
		Shape BuildCreature(const Candidate& a_creature, const Settings& a_settings, const RE::NiPoint3& a_eye)
		{
			const auto& shroud = *a_creature.shroud;
			const auto& look = a_creature.look;
			auto&       actor = *a_creature.actor;
			const bool  isDead = actor.IsDead();
			Shape       shape;
			if (look.isPool) {
				shape = BuildPool(look);
			} else {
				shape.reach = shroud.kind == Kind::kMote ? 300.0f : 600.0f;
				shape.strength = GetStrength(a_creature.tier);
				shape.air = 1.0f;
				shape.smokeReach = a_settings.smokeReach;
				shape.smokeDensity = a_settings.smokeDensity;
				const float size = Clean(look.sizeScale, 1.0f, 4.0f);
				if (shroud.kind == Kind::kMote) {
					PlaceMote(shroud, a_settings, look, size, isDead, shape);
				} else if (size > 0.0f) {
					const float scale = GetScale(actor);
					const bool  isFolding = size < 1.0f;
					// Her black mesh cannot shrink, so darkness stands in for it while she folds up.
					shape.solid = shroud.kind == Kind::kMaiden && !isFolding;
					if (shroud.kind == Kind::kHusk) {
						// It has no body: only the light is missing where one would be. The spread counts by a third on each side, as its darkness fades.
						shape.pure = true;
						shape.smokeReach = a_settings.huskSpread;
						shape.smokeDensity = a_settings.huskDarkness / (kHuskThickness + a_settings.huskSpread * 2.0f / 3.0f);
						if (const float burnt = Clean(look.burnt, 0.0f, 1.0f); burnt > 0.0f) {
							// Sunlight leaves a thin, flickering figure of it, and hardly any shadow around.
							const float flicker = 0.75f + 0.25f * std::sin(time * 23.0f) * std::sin(time * 13.0f + 1.0f);
							shape.smokeReach = std::lerp(shape.smokeReach, 22.0f * flicker, burnt);
							shape.smokeDensity = std::lerp(shape.smokeDensity, 0.06f * flicker, burnt);
							shape.strength *= 1.0f - 0.8f * burnt;
						}
					}
					PlaceBones(shroud, GetAnatomy(shroud.kind).segments, scale, shape);
					if (shroud.head && !isDead)
						PlaceEyes(shroud, a_settings, scale, a_eye, shape);
					if (isFolding)
						Fold(shape, shroud.kind == Kind::kMaiden ? Drawing::GetCenter(shape) : ToPoint(actor.GetPosition()), size);
				}
			}
			shape.reach *= Clean(look.reachScale, 1.0f, 10.0f);
			shape.strength *= Clean(look.strengthScale, 1.0f, 10.0f);
			shape.air *= shroud.airDarkness;  // The air must not darken through walls
			if (shape.pure)
				shape.smokeDensity *= shroud.airDarkness;  // It is as wide as a room
			Drawing::ShrinkNearCamera(shape, ToPoint(a_eye));
			return shape;
		}

		Model ChooseModel(const Candidate& a_creature)
		{
			// Inside a pool, folding up or gone: its model must not come back, not even when it has no place.
			const auto& look = a_creature.look;
			if (look.isPool || look.undrawn || Clean(look.sizeScale, 1.0f, 4.0f) < 1.0f)
				return Model::kHidden;
			if (!a_creature.shroud->active)
				return Model::kShown;
			switch (a_creature.shroud->kind) {
			case Kind::kMaiden:
				return Model::kBlack;
			case Kind::kHusk:
				return Model::kWeapons;
			default:
				return Model::kHidden;
			}
		}

		/** @brief The shroud either ring wraps around the player. */
		Shape BuildWearer(RE::PlayerCharacter& a_player, const RE::NiPoint3& a_eye)
		{
			Shape shape;
			shape.solid = true;
			shape.reach = 300.0f;
			shape.strength = 1.0f;
			shape.air = 0.3f;
			shape.smokeReach = 25.0f;
			shape.smokeDensity = 0.1f;
			shape.onPlayer = true;

			const auto* camera = RE::PlayerCamera::GetSingleton();
			const bool  inFirstPerson = REL::Module::IsVR() || (camera && camera->IsInFirstPerson());
			const auto  prepare = [](Shroud& a_shroud, RE::NiAVObject* a_root, std::span<const BoneSegment> a_segments) {
				if (a_shroud.root.get() == a_root)
					return;
				Release(a_shroud);
				if (a_root)
					FindBones(a_shroud, *a_root, a_segments, nullptr);
			};
			if (!inFirstPerson) {
				prepare(wearer, a_player.Get3D(false), kHumanoidSegments);
				PlaceBones(wearer, kHumanoidSegments, GetScale(a_player), shape);
				return shape;
			}
			// In first person the whole body stands still at best, so a plain one is put below the camera, and only the arms are real.
			prepare(wearerArms, a_player.Get3D(true), kArmSegments);
			PlaceBones(wearerArms, kArmSegments, 1.0f, shape);
			const RE::NiPoint3 feet = a_player.GetPosition();
			const float        chest = std::max(a_eye.z - 45.0f, feet.z + 20.0f);
			const Point        hip{ feet.x, feet.y, std::lerp(feet.z, chest, 0.6f) };
			shape.capsules[shape.capsuleCount++] = MakeCapsule({ feet.x, feet.y, feet.z + 10.0f }, hip, 8.0f);
			shape.capsules[shape.capsuleCount++] = MakeCapsule(hip, { feet.x, feet.y, chest }, 11.0f);
			shape.smokeDensity *= 0.3f;
			Drawing::ShrinkNearCamera(shape, ToPoint(a_eye));
			return shape;
		}

		constexpr float kLanternRadius = 5.0f;

		Shape BuildLantern(const Point& a_position, const RE::NiPoint3& a_eye)
		{
			Shape shape;
			shape.reach = 250.0f;
			shape.strength = 1.5f;
			shape.air = 0.3f;
			shape.smokeReach = 20.0f;
			shape.smokeDensity = 0.15f;
			shape.onPlayer = true;
			shape.capsules[shape.capsuleCount++] = MakeCapsule(a_position, a_position, kLanternRadius);
			Drawing::ShrinkNearCamera(shape, ToPoint(a_eye));
			return shape;
		}

		/** @brief Applies the limits for the player's screen to an attack, a weapon's smoke or Gloom. */
		void LimitShape(Shape& a_shape, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_player)
		{
			if (a_shape.priority == Visuals::Priority::kFallenSun)
				Drawing::KeepAway(a_shape, ToPoint(a_player), Drawing::kSunDistance);
			Drawing::ThinNearCamera(a_shape, ToPoint(a_eye));
			if (a_shape.onPlayer) {
				a_shape.strength *= 0.5f;
				a_shape.smokeDensity *= 0.3f;
			}
		}

		Claim GetClaim(Visuals::Priority a_priority)
		{
			switch (a_priority) {
			case Visuals::Priority::kFallenSun:
				return Claim::kSun;
			case Visuals::Priority::kWeapon:
				return Claim::kWeapon;
			case Visuals::Priority::kGloom:
				return Claim::kGloom;
			default:
				return Claim::kAttack;
			}
		}

		bool AddBody(const Shape& a_shape)
		{
			DarkLightAPI::Body body{};
			body.capsules = a_shape.capsules.data();
			body.capsuleCount = a_shape.capsuleCount;
			body.solid = a_shape.pure ? 2u : a_shape.solid ? 1u : 0u;
			body.reach = a_shape.reach;
			body.strength = a_shape.strength;
			body.air = a_shape.air;
			body.smokeReach = a_shape.smokeReach;
			body.smokeDensity = a_shape.smokeDensity;
			std::ranges::copy(a_shape.glowColor, body.glowColor);
			body.glowRadius = a_shape.glowRadius;
			body.glowHalo = a_shape.glowHalo;
			std::ranges::copy(a_shape.glows, body.glows);
			return darkLight->AddBody(&body) != 0;
		}

		// ---- The frame

		Enchantment GetEnchantment(const RE::Actor& a_actor)
		{
			const auto* cold = Forms::Get<RE::BGSKeyword>(FormIDs::KW_Cold);
			const auto* poison = Forms::Get<RE::BGSKeyword>(FormIDs::KW_Poison);
			for (const bool isLeft : { false, true }) {
				const auto* object = a_actor.GetEquippedObject(isLeft);
				const auto* weapon = object ? object->As<RE::TESObjectWEAP>() : nullptr;
				if (weapon && cold && weapon->HasKeyword(cold))
					return Enchantment::kCold;
				if (weapon && poison && weapon->HasKeyword(poison))
					return Enchantment::kPoison;
			}
			return Enchantment::kNone;
		}

		/** @brief Brings what is known of a creature up to date. Null for one without a model. */
		Shroud* UpdateShroud(RE::Actor& a_actor, Kind a_kind, const ActorLook& a_look, const RE::NiPoint3& a_eye, float a_frameTime)
		{
			auto* root = a_actor.Get3D(false);
			if (!root)
				return nullptr;
			auto& shroud = shrouds[a_actor.GetFormID()];
			if (shroud.root.get() != root || shroud.kind != a_kind) {
				Release(shroud);
				shroud = {};
				shroud.kind = a_kind;
				const auto& anatomy = GetAnatomy(a_kind);
				FindBones(shroud, *root, anatomy.segments, anatomy.head);
				const auto* base = a_actor.GetActorBase();
				const char* name = base ? base->GetFullName() : nullptr;
				shroud.name = name ? name : "";
			}
			shroud.frame = currentFrame;
			shroud.level = a_actor.GetLevel();
			if (a_kind == Kind::kHusk) {
				shroud.weaponTimer -= a_frameTime;
				if (shroud.weaponTimer <= 0.0f) {
					shroud.weaponTimer = kWeaponInterval;
					shroud.enchantment = GetEnchantment(a_actor);
				}
			}
			UpdateSight(shroud, a_actor, a_look, a_eye, a_frameTime);
			return &shroud;
		}

		void FindCreatures(const Visuals::Frame& a_scene, const RE::NiPoint3& a_eye, float a_frameTime, std::vector<Candidate>& a_creatures)
		{
			const auto* lists = RE::ProcessLists::GetSingleton();
			if (!lists)
				return;
			for (const auto& handle : lists->highActorHandles) {
				const auto actor = handle.get();
				if (!actor || actor->IsPlayerRef() || !actor->Is3DLoaded() || actor->IsDisabled() || a_eye.GetDistance(actor->GetPosition()) > kMaxDistance)
					continue;
				const auto kind = Forms::GetKind(*actor);
				if (kind == Kind::kNone)
					continue;
				const auto      found = std::ranges::find(a_scene.looks, actor->GetFormID(), &ActorLook::actor);
				const ActorLook look = found != a_scene.looks.end() ? *found : ActorLook{};
				if (auto* shroud = UpdateShroud(*actor, kind, look, a_eye, a_frameTime))
					a_creatures.push_back({ actor, shroud, Forms::GetTier(*actor), look });
			}
		}

		void PublishDrawn()
		{
			std::vector<Drawn> creatures;
			for (const auto& [formID, shroud] : shrouds) {
				if (shroud.active)
					creatures.push_back({ shroud.name, shroud.level });
			}
			std::ranges::sort(creatures, [](const auto& a_first, const auto& a_second) { return std::tie(a_first.name, a_first.level) < std::tie(a_second.name, a_second.level); });
			const std::scoped_lock lock(drawnLock);
			drawn = std::move(creatures);
		}

		void ReleaseAll()
		{
			for (auto& [formID, shroud] : shrouds)
				Release(shroud);
			shrouds.clear();
			Release(wearer);
			Release(wearerArms);
			shapeSight.Clear();
			PublishDrawn();
			FlushReleases();
		}

		/** @brief The night of a fight. Eyes, embers and what carries light of its own stand out in it all the more. */
		void DimWorld(const Visuals::Frame& a_scene, const Settings& a_settings, bool a_isWearer)
		{
			constexpr std::array kTint{ 1.08f, 1.0f, 0.86f };  // What is left is a little blue, as at night
			constexpr float      kClearing = 700.0f;
			const float          full = a_scene.isInside ? a_settings.nightInside : a_settings.nightOutside * std::lerp(Rules::kNightlight, 1.0f, a_scene.daylight);
			const float          amount = full * a_scene.night * a_settings.darknessIntensity / 100.0f * (a_isWearer ? Drawing::kRingDimming : 1.0f);
			if (!(amount > 0.0f))
				return;
			const std::array absorption{ amount * kTint[0], amount * kTint[1], amount * kTint[2] };
			darkLight->DimWorld(absorption.data(), a_scene.hasLight ? kClearing : 0.0f);
		}

		void Collect(const DarkLightAPI::FrameInfo* a_frame, void*)
		{
			const auto settings = Settings::Get();
			drawing = settings.enabled;
			auto*      player = RE::PlayerCharacter::GetSingleton();
			if (!settings.enabled || !player || !Forms::IsLoaded()) {
				ReleaseAll();
				return;
			}
			++currentFrame;
			const RE::NiPoint3 eye{ a_frame->eye[0], a_frame->eye[1], a_frame->eye[2] };
			const RE::NiPoint3 playerCenter = player->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 70.0f };
			auto*              ui = RE::UI::GetSingleton();
			if (!ui || !ui->GameIsPaused())
				time = std::fmod(time + a_frame->frameTime, 3600.0f);

			auto                          scene = Visuals::Take();
			std::vector<Candidate>        creatures;
			std::vector<Item>             items;
			std::vector<Drawing::Request> requests;
			const auto                    request = [&](Claim a_claim, bool a_inSight, float a_distance, Item a_item) {
				requests.push_back({ a_claim, a_inSight, a_distance });
				items.push_back(std::move(a_item));
			};

			const bool isWearer = scene.ringWearer != 0 && scene.ringWearer == player->GetFormID() && player->Is3DLoaded();
			if (isWearer) {
				Item item{ BuildWearer(*player, eye) };
				if (scene.lanternLit && item.shape.capsuleCount < item.shape.capsules.size())
					item.shape.capsules[item.shape.capsuleCount++] = MakeCapsule(scene.lantern, scene.lantern, kLanternRadius);
				if (Drawing::IsUsable(item.shape))
					request(Claim::kWearer, true, 0.0f, std::move(item));
			} else {
				Release(wearer);
				Release(wearerArms);
				if (Item item{ BuildLantern(scene.lantern, eye) }; scene.lanternLit && Drawing::IsUsable(item.shape))
					request(Claim::kLantern, true, 0.0f, std::move(item));
			}

			shapeSight.BeginFrame();
			for (auto& shape : scene.shapes) {
				if (!Drawing::IsUsable(shape))
					continue;
				const bool inSight = FadeAir(shape, eye, a_frame->frameTime);
				LimitShape(shape, eye, playerCenter);
				request(GetClaim(shape.priority), inSight, std::max(Drawing::GetSkinDistance(shape, ToPoint(eye)), 0.0f), { shape });
			}
			shapeSight.EndFrame();

			FindCreatures(scene, eye, a_frame->frameTime, creatures);
			for (auto& creature : creatures) {
				if (creature.look.undrawn)
					continue;
				Item item{ BuildCreature(creature, settings, eye), &creature };
				if (!Drawing::IsUsable(item.shape))
					continue;
				const float distance = eye.GetDistance(creature.look.isPool ? ToNiPoint(creature.look.poolCenter) : creature.actor->GetPosition());
				request(Claim::kCreature, creature.shroud->inSight, distance * (creature.shroud->active ? kHeldPlace : 1.0f), std::move(item));
			}

			std::vector<Shape>      shapes;
			std::vector<Candidate*> owners;
			for (const auto index : Drawing::SharePlaces(requests)) {
				shapes.push_back(items[index].shape);
				owners.push_back(items[index].creature);
				shapes.back().strength *= settings.darknessIntensity / 100.0f;
			}
			DimWorld(scene, settings, isWearer);
			const std::array points{ ToPoint(eye), ToPoint(playerCenter) };
			Drawing::KeepBrightness(shapes, points);

			for (auto& [formID, shroud] : shrouds)
				shroud.active = false;
			for (std::size_t i = 0; i < shapes.size(); ++i) {
				if (isWearer)
					shapes[i].strength *= Drawing::kRingDimming;
				// Refused when other plugins have taken the places: they add bodies too.
				if (AddBody(shapes[i]) && owners[i])
					owners[i]->shroud->active = true;
			}
			for (const auto& creature : creatures)
				SetModel(*creature.shroud, ChooseModel(creature), a_frame->canBlacken != 0);

			std::erase_if(shrouds, [](auto& a_entry) {
				if (a_entry.second.frame == currentFrame)
					return false;
				Release(a_entry.second);
				return true;
			});
			PublishDrawn();
			FlushReleases();
		}

		void Stop(void*)
		{
			drawing = false;
			ReleaseAll();
		}
	}

	bool Connect()
	{
		using GetInterface = const DarkLightAPI::Interface* (*)(std::uint32_t);
		const auto module = GetModuleHandleW(L"DarkLight.dll");
		const auto get = module ? reinterpret_cast<GetInterface>(GetProcAddress(module, "DarkLight_GetInterface")) : nullptr;
		darkLight = get ? get(DarkLightAPI::kInterfaceVersion) : nullptr;
		if (!darkLight) {
			logger::error("Dark Light {}; the creatures keep their plain black models", !module ? "is not installed" : !get ? "is too old" : "is off or too old (see DarkLight.log)");
			return false;
		}
		static constexpr DarkLightAPI::Callbacks kCallbacks{ Collect, Stop };
		connected = darkLight->Register("Terrors of the Void", &kCallbacks, nullptr) != 0;
		return connected;
	}

	bool IsConnected()
	{
		return connected;
	}

	bool IsDrawing()
	{
		return drawing;
	}

	std::vector<Drawn> GetDrawn()
	{
		const std::scoped_lock lock(drawnLock);
		return drawn;
	}
}
