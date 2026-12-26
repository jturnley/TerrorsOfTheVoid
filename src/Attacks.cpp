#include "Attacks.h"

#include "FormIDs.h"
#include "Shapes.h"
#include "Sunlight.h"

namespace Terrors::Attacks
{
	using namespace Rules;

	namespace
	{
		constexpr float kStepHeight = 40.0f;  // What a serpent climbs
		constexpr float kDropHeight = 120.0f;
		constexpr float kFootRadius = 20.0f;

		struct Serpent
		{
			RE::ActorHandle                caster;
			RE::SpellItem*                 spell = nullptr;
			RE::NiPoint3                   direction;
			std::vector<Visuals::Point>    trail;  // Newest first
			std::unordered_set<RE::FormID> hit;
			float                          age = 0.0f;
			float                          distance = 0.0f;
			float                          fade = 1.0f;
			bool                           ended = false;
		};

		struct Sun
		{
			RE::ActorHandle caster;
			RE::ActorHandle target;
			RE::NiPoint3    position;
			RE::NiPoint3    direction;
			float           damage = 0.0f;
			float           age = 0.0f;
			float           collapse = 0.0f;
			float           fade = 1.0f;
			bool            falling = false;
			bool            abandoned = false;  // Its caster died
		};

		struct Pool
		{
			RE::ActorHandle caster;
			RE::NiPoint3    center;
			float           age = 0.0f;
			float           pulse = 0.0f;
			bool            drawn = true;
		};

		struct Breath
		{
			RE::NiPoint3 mouth;
			RE::NiPoint3 direction;
			float        age = 0.0f;
		};

		struct Ring
		{
			RE::NiPoint3 center;
			float        age = 0.0f;
		};

		struct Implosion
		{
			RE::NiPoint3 center;
			float        size = 0.0f;
			float        age = 0.0f;
		};

		struct Eclipse
		{
			RE::ActorHandle caster;
			RE::FormID      casterID = 0;
			float           age = 0.0f;
		};

		struct Lance
		{
			RE::NiPoint3 tip;
			RE::NiPoint3 direction;
			float        fade = 1.0f;
			bool         flying = true;
		};

		struct Clinging
		{
			double until = 0.0;
			float  strength = 0.0f;
		};

		double                                   now = 0.0;
		const RE::TESForm*                       playerPlace = nullptr;  // The interior or worldspace the player is in: positions mean something else in another
		std::vector<Serpent>                     serpents;
		std::vector<Sun>                         suns;
		std::vector<Pool>                        pools;
		std::vector<Breath>                      breaths;
		std::vector<Ring>                        rings;
		std::vector<Implosion>                   implosions;
		std::vector<Eclipse>                     eclipses;
		std::unordered_map<RE::FormID, Lance>    lances;
		std::unordered_map<RE::FormID, Clinging> gloom;
		std::unordered_set<RE::FormID>           landedArrows;
		Cooldowns                                grasping;
		Cooldowns                                collapses;

		const RE::TESForm* GetPlace()
		{
			const auto* player = RE::PlayerCharacter::GetSingleton();
			const auto* cell = player ? player->GetParentCell() : nullptr;
			if (cell && cell->IsInteriorCell())
				return cell;
			return cell ? player->GetWorldspace() : nullptr;
		}

		/** @brief Everything that is on its way or lies somewhere. */
		void DropAttacks()
		{
			serpents.clear();
			suns.clear();
			pools.clear();
			breaths.clear();
			rings.clear();
			implosions.clear();
			eclipses.clear();
			lances.clear();
		}

		Visuals::Point ToPoint(const RE::NiPoint3& a_point)
		{
			return { a_point.x, a_point.y, a_point.z };
		}

		RE::NiPoint3 Flatten(RE::NiPoint3 a_vector)
		{
			a_vector.z = 0.0f;
			return a_vector.Length() > 1e-3f ? a_vector / a_vector.Length() : RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
		}

		/** @brief Still in the world where its attack is: nothing outlives the unloading of its caster. */
		RE::NiPointer<RE::Actor> GetCaster(const RE::ActorHandle& a_handle)
		{
			auto actor = a_handle.get();
			return actor && actor->Is3DLoaded() && actor->GetParentCell() && !actor->IsDisabled() && !actor->IsMarkedForDeletion() ? actor : nullptr;
		}

		/** @brief Closest hit on the world itself: creatures, items and triggers are passed through. */
		class WorldCollector : public RE::hkpClosestRayHitCollector
		{
		public:
			void AddRayHit(const RE::hkpCdBody& a_body, const RE::hkpShapeRayCastCollectorOutput& a_hit) override
			{
				const RE::hkpCdBody* body = std::addressof(a_body);
				while (body->parent)
					body = body->parent;
				switch (static_cast<const RE::hkpCollidable*>(body)->GetCollisionLayer()) {
				case RE::COL_LAYER::kStatic:
				case RE::COL_LAYER::kAnimStatic:
				case RE::COL_LAYER::kTransparent:
				case RE::COL_LAYER::kTransparentSmall:
				case RE::COL_LAYER::kTransparentSmallAnim:
				case RE::COL_LAYER::kTrees:
				case RE::COL_LAYER::kProps:
				case RE::COL_LAYER::kTerrain:
				case RE::COL_LAYER::kGround:
				case RE::COL_LAYER::kStairHelper:
					RE::hkpClosestRayHitCollector::AddRayHit(a_body, a_hit);
					break;
				default:
					break;
				}
			}
		};

		struct WorldHit
		{
			RE::NiPoint3 position;
			float        steepness = 0.0f;  // z of the surface's normal: 1 for a floor, 0 for a wall
		};

		std::optional<WorldHit> CastRay(const RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			auto* world = a_cell ? a_cell->GetbhkWorld() : nullptr;
			if (!world)
				return std::nullopt;
			const float     scale = RE::bhkWorld::GetWorldScale();
			RE::bhkPickData pick{};
			pick.rayInput.from = a_from * scale;
			pick.rayInput.to = a_to * scale;
			pick.rayInput.enableShapeCollectionFilter = false;
			pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kProjectile);
			WorldCollector collector;
			collector.Reset();
			pick.closestRayHitCollector = &collector;
			world->PickObject(pick);
			if (!collector.HasHit())
				return std::nullopt;
			const auto& hit = collector.rayHit;
			return WorldHit{ a_from + (a_to - a_from) * hit.hitFraction, hit.normal.quad.m128_f32[2] };
		}

		template <class Visitor>
		void ForEachProjectile(Visitor&& a_visit)
		{
			auto* manager = RE::Projectile::Manager::GetSingleton();
			if (!manager)
				return;
			static std::vector<RE::ProjectileHandle> handles;
			handles.clear();
			{
				RE::BSSpinLockGuard lock(manager->projectileLock);
				for (const auto* list : { &manager->unlimited, &manager->limited, &manager->pending })
					handles.insert(handles.end(), list->begin(), list->end());
			}
			for (const auto& handle : handles) {
				if (const auto projectile = handle.get())
					a_visit(*projectile);
			}
		}

		bool IsLight(const RE::EffectSetting* a_effect)
		{
			return a_effect && a_effect->HasArchetype(RE::EffectArchetypes::ArchetypeID::kLight);
		}

		bool IsLight(const RE::MagicItem* a_spell)
		{
			return a_spell && std::ranges::any_of(a_spell->effects, [](const auto* a_effect) { return a_effect && IsLight(a_effect->baseEffect); });
		}

		const RE::TESObjectLIGH* GetTorch(const RE::Actor& a_actor)
		{
			const auto* held = a_actor.GetEquippedObject(true);
			const auto* light = held ? held->As<RE::TESObjectLIGH>() : nullptr;
			return light && light != Forms::Get(FormIDs::LI_SnuffedLantern) ? light : nullptr;
		}

		void HitAround(const Serpent& a_serpent, RE::Actor& a_caster, std::unordered_set<RE::FormID>& a_hit)
		{
			const auto&        head = a_serpent.trail.front();
			const RE::NiPoint3 center{ head.x, head.y, head.z };
			ForEachActor([&](RE::Actor& a_target) {
				const auto offset = a_target.GetPosition() - center;
				if (std::abs(offset.z) > kSerpentHeight || std::hypot(offset.x, offset.y) > kSerpentRadius + kFootRadius)
					return;
				if (a_hit.contains(a_target.GetFormID()) || !CanBeHit(a_target) || !IsEnemy(a_caster, a_target))
					return;
				a_hit.insert(a_target.GetFormID());
				Note("Serpent reaches {} after {:.0f} units", Describe(&a_target), a_serpent.distance);
				Gameplay::Hit(&a_caster, a_target, *a_serpent.spell);
				// In a spell of its own, or the Gloom bonus of the damage would strengthen it too.
				if (auto* slow = Forms::Get<RE::SpellItem>(FormIDs::SP_SerpentSlow))
					Gameplay::Hit(&a_caster, a_target, *slow);
			});
		}

		/** @brief False when there is nothing left of it. */
		bool Move(Serpent& a_serpent, float a_frameTime)
		{
			const auto caster = GetCaster(a_serpent.caster);
			if (!caster)
				return false;
			a_serpent.age += a_frameTime;
			// Short steps, so that a slow frame neither skips a target nor a wall.
			for (float left = kSerpentSpeed * a_frameTime; left > 0.0f && !a_serpent.ended; left -= kTrailSpacing) {
				const auto&        head = a_serpent.trail.front();
				const RE::NiPoint3 from{ head.x, head.y, head.z };
				const float        step = std::min(left, kTrailSpacing);
				const auto         next = StepAlongFloor(caster->GetParentCell(), from, a_serpent.direction, step);
				if (!next || a_serpent.distance >= kSerpentRange) {
					a_serpent.ended = true;
					break;
				}
				a_serpent.distance += step;
				if (a_serpent.trail.size() < 2 || next->GetDistance({ a_serpent.trail[1].x, a_serpent.trail[1].y, a_serpent.trail[1].z }) >= kTrailSpacing)
					a_serpent.trail.insert(a_serpent.trail.begin(), ToPoint(*next));
				else
					a_serpent.trail.front() = ToPoint(*next);
				if (a_serpent.trail.size() > static_cast<std::size_t>(kSerpentLength / kTrailSpacing) + 2)
					a_serpent.trail.pop_back();
				HitAround(a_serpent, *caster, a_serpent.hit);
			}
			if (a_serpent.ended && a_serpent.fade >= 1.0f)
				Note("Serpent ends after {:.0f} units", a_serpent.distance);
			if (a_serpent.ended)
				a_serpent.fade -= a_frameTime / 0.4f;
			return a_serpent.fade > 0.0f;
		}

		void Burst(const Sun& a_sun, RE::Actor& a_caster)
		{
			Note("Sun of {} bursts after {:.1f} s", Describe(&a_caster), a_sun.age);
			auto* spell = Forms::Get<RE::SpellItem>(FormIDs::SP_FallenSunBurst);
			if (!spell)
				return;
			ForEachActor([&](RE::Actor& a_target) {
				const auto  center = GetCenter(a_target);
				const float share = GetSunShare(center.GetDistance(a_sun.position));
				if (share > 0.0f && CanBeHit(a_target) && IsEnemy(a_caster, a_target) && IsWayClear(a_caster.GetParentCell(), a_sun.position, center))
					Gameplay::Hit(&a_caster, a_target, *spell, a_sun.damage * share);
			});
		}

		bool Move(Sun& a_sun, float a_frameTime)
		{
			const auto caster = GetCaster(a_sun.caster);
			if (!caster)
				return false;
			if (caster->IsDead() && !std::exchange(a_sun.abandoned, true))
				Note("Sun fades: {} is dead", Describe(caster.get()));
			if (!a_sun.abandoned && IsSunSpellNear(a_sun.position, kSunTouch)) {
				Note("Sunlight destroys the sun of {}", Describe(caster.get()));
				a_sun.abandoned = true;
			}
			if (a_sun.abandoned) {
				a_sun.fade -= a_frameTime / 0.7f;
				return a_sun.fade > 0.0f;
			}
			a_sun.age += a_frameTime;
			if (a_sun.falling) {
				a_sun.collapse += a_frameTime / kSunCollapseTime;
				if (a_sun.collapse < 1.0f)
					return true;
				Burst(a_sun, *caster);
				return false;
			}
			float distance = kSunSpeed * a_frameTime;
			if (const auto target = a_sun.target.get(); target && CanBeHit(*target)) {
				const auto  way = GetCenter(*target) - a_sun.position;
				const float length = way.Length();
				if (length > 1.0f)
					a_sun.direction = way / length;
				distance = std::min(distance, length);
			}
			const auto next = a_sun.position + a_sun.direction * distance;
			if (!IsWayClear(caster->GetParentCell(), a_sun.position, next + a_sun.direction * 20.0f) || a_sun.age >= kSunTime)
				a_sun.falling = true;
			else
				a_sun.position = next;
			return true;
		}

		bool Move(Pool& a_pool, float a_frameTime)
		{
			const auto caster = GetCaster(a_pool.caster);
			a_pool.age += a_frameTime;
			if (!caster || a_pool.age >= kPoolTime)
				return false;
			a_pool.pulse -= a_frameTime;
			if (a_pool.pulse <= 0.0f) {
				a_pool.pulse = 1.0f;
				ForEachActor([&](RE::Actor& a_target) {
					const auto offset = a_target.GetPosition() - a_pool.center;
					if (std::abs(offset.z) < 80.0f && std::hypot(offset.x, offset.y) < kPoolRadius && IsVictim(*caster, a_target))
						ApplyGloom(*caster, a_target);
				});
			}
			return true;
		}

		Visuals::Shape DrawPool(const Pool& a_pool)
		{
			Visuals::Shape shape;
			const float    size = Envelope(a_pool.age, 0.4f, 0.7f, kPoolTime);
			shape.capsuleCount = Shapes::Pool(ToPoint(a_pool.center), size, shape.capsules);
			shape.reach = 200.0f;
			shape.strength = 3.0f * size;
			shape.air = 0.5f;
			shape.smokeReach = 25.0f * size;
			shape.smokeDensity = 0.15f;
			return shape;
		}

		/** @brief The player has no body of darkness to change, so an Eclipse of the player is one of its own: no core, only the light it takes. */
		Visuals::Shape DrawEclipse(RE::Actor& a_caster, float a_strength)
		{
			Visuals::Shape shape;
			auto           feet = a_caster.GetPosition();
			auto           head = feet;
			feet.z += 20.0f;
			head.z += 100.0f;
			shape.solid = true;
			shape.reach = 1500.0f * a_strength;
			shape.strength = 6.0f * a_strength;
			shape.air = 1.0f;
			shape.onPlayer = a_caster.IsPlayerRef();
			shape.capsules[0] = { { feet.x, feet.y, feet.z }, 4.0f, { head.x, head.y, head.z }, 0.0f };
			shape.capsuleCount = 1;
			return shape;
		}

		/** @brief A shape with a black core cannot thin out; it shrinks to nothing around its middle. */
		void Shrink(Visuals::Shape& a_shape, float a_scale)
		{
			const float scale = std::clamp(a_scale, 0.0f, 1.0f);
			for (std::uint32_t i = 0; i < a_shape.capsuleCount; ++i)
				a_shape.capsules[i].radius *= scale;
			a_shape.strength *= scale;
			a_shape.smokeReach *= scale;
			a_shape.glowRadius *= scale;
			for (auto& glow : a_shape.glows)
				glow.brightness *= scale;
		}

		bool IsLance(const RE::TESForm* a_base)
		{
			static const RE::TESForm* lance = Forms::Get(FormIDs::PR_BlackLance);
			return lance && a_base == lance;
		}

		/** @brief The arrow of a Shadow or better leaves a pool where it lands, unless it lands in somebody. */
		void CheckArrow(RE::Projectile& a_projectile, std::unordered_set<RE::FormID>& a_stillThere)
		{
			auto& data = a_projectile.GetProjectileRuntimeData();
			if (!data.ammoSource || data.impacts.empty())
				return;
			const auto id = a_projectile.GetFormID();
			a_stillThere.insert(id);
			if (landedArrows.contains(id))
				return;
			const auto shooterRef = data.shooter.get();
			auto*      shooter = shooterRef ? shooterRef->As<RE::Actor>() : nullptr;
			if (!shooter || Forms::GetKind(*shooter) != Kind::kHusk || Forms::GetTier(*shooter) == Tier::kHusk)
				return;
			for (const auto* impact : data.impacts) {
				const auto struck = impact ? impact->collidee.get() : nullptr;
				if (struck && struck->As<RE::Actor>())
					return;
			}
			const auto target = shooter->GetActorRuntimeData().currentCombatTarget.get();
			const auto floor = StepAlongFloor(shooter->GetParentCell(), a_projectile.GetPosition(), {}, 0.0f);
			if (target && floor && TryGrasping(target->GetFormID()))
				StartPool(*shooter, *floor, true);
		}

		void WatchProjectiles(float a_frameTime)
		{
			std::unordered_set<RE::FormID> arrows;
			for (auto& [id, lance] : lances)
				lance.flying = false;
			ForEachProjectile([&](RE::Projectile& a_projectile) {
				CheckArrow(a_projectile, arrows);
				if (!IsLance(a_projectile.GetBaseObject()) || !a_projectile.Is3DLoaded())
					return;
				const auto& data = a_projectile.GetProjectileRuntimeData();
				if (!data.impacts.empty() || data.flags.any(RE::Projectile::Flags::kDestroyed))
					return;
				if (!lances.contains(a_projectile.GetFormID()))
					Note("Lance flies");
				auto& lance = lances[a_projectile.GetFormID()];
				lance.flying = true;
				lance.fade = 1.0f;
				lance.tip = a_projectile.GetPosition();
				if (const float speed = data.linearVelocity.Length(); speed > 1.0f)
					lance.direction = data.linearVelocity / speed;
				else if (lance.direction.Length() < 0.5f)
					lance.direction = GetAim(a_projectile);
			});
			landedArrows = std::move(arrows);
			std::erase_if(lances, [&](auto& a_entry) {
				auto& lance = a_entry.second;
				if (!lance.flying)
					lance.fade -= a_frameTime / 0.25f;
				return lance.fade <= 0.0f;
			});
		}

		void UpdateGloom(float a_frameTime, Visuals::Frame& a_frame)
		{
			auto* keyword = Forms::Get<RE::BGSKeyword>(FormIDs::KW_Gloom);
			std::erase_if(gloom, [&](auto& a_entry) {
				auto& [id, clinging] = a_entry;
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!actor || !keyword || !actor->Is3DLoaded() || actor->IsDead())
					return true;
				const bool clings = now < clinging.until && actor->HasMagicEffectWithKeyword(keyword) && !Gameplay::HasLight(*actor);
				clinging.strength = std::clamp(clinging.strength + (clings ? a_frameTime : -a_frameTime) / 0.5f, 0.0f, 1.0f);
				if (clinging.strength <= 0.0f)
					return now >= clinging.until;
				auto feet = actor->GetPosition();
				auto head = feet;
				feet.z += 10.0f;
				head.z += std::max(actor->GetHeight() * 0.85f, 30.0f);
				auto shape = Shapes::Gloom(ToPoint(feet), ToPoint(head), clinging.strength);
				shape.onPlayer = actor->IsPlayerRef();
				a_frame.shapes.push_back(shape);
				return false;
			});
		}

		/** @brief Ages every entry and adds the shape that goes with its progress. */
		template <class T, class Draw>
		void Play(std::vector<T>& a_entries, float a_frameTime, float a_length, Visuals::Frame& a_frame, Draw&& a_draw)
		{
			std::erase_if(a_entries, [&](T& a_entry) {
				a_entry.age += a_frameTime;
				if (a_entry.age >= a_length)
					return true;
				a_frame.shapes.push_back(a_draw(a_entry, a_entry.age / a_length));
				return false;
			});
		}
	}

	double Now()
	{
		return now;
	}

	std::string Describe(const RE::TESForm* a_form)
	{
		if (!a_form)
			return "nobody";
		auto*       ref = const_cast<RE::TESForm*>(a_form)->As<RE::TESObjectREFR>();
		const char* name = ref ? ref->GetDisplayFullName() : a_form->GetName();
		return std::format("{} {:08X}", name && *name ? name : "?", a_form->GetFormID());
	}

	RE::NiPoint3 GetForward(const RE::Actor& a_actor)
	{
		const float angle = a_actor.GetAngleZ();
		return { std::sin(angle), std::cos(angle), 0.0f };
	}

	RE::NiPoint3 GetAim(const RE::TESObjectREFR& a_ref)
	{
		const float pitch = a_ref.GetAngleX();
		const float yaw = a_ref.GetAngleZ();
		return { std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch) };
	}

	RE::NiPoint3 GetCenter(RE::Actor& a_actor)
	{
		if (Forms::GetKind(a_actor) == Kind::kMote) {
			static const RE::BSFixedString body = "Witchlight Body";
			if (const auto* node = a_actor.GetNodeByName(body))
				return node->world.translate;
		}
		return a_actor.CalculateLOSLocation(RE::ACTOR_LOS_LOCATION::kTorso);
	}

	bool CanBeHit(RE::Actor& a_actor)
	{
		return !a_actor.IsDead() && a_actor.Is3DLoaded() && !a_actor.IsDisabled() && !a_actor.IsInKillMove() && !a_actor.IsGhost();
	}

	bool IsEnemy(RE::Actor& a_caster, RE::Actor& a_target)
	{
		if (std::addressof(a_caster) == std::addressof(a_target))
			return false;
		if (a_caster.IsPlayerRef() && a_target.IsPlayerTeammate())
			return false;
		if (a_target.GetCommandingActor().get() == std::addressof(a_caster) || a_caster.GetCommandingActor().get() == std::addressof(a_target))
			return false;
		if (a_caster.GetActorRuntimeData().currentCombatTarget.get().get() == std::addressof(a_target))
			return true;
		return a_caster.IsHostileToActor(std::addressof(a_target)) || a_target.IsHostileToActor(std::addressof(a_caster));
	}

	bool IsVictim(RE::Actor& a_caster, RE::Actor& a_target)
	{
		if (IsEnemy(a_caster, a_target))
			return true;
		// The dead have no enemies in the game's eyes: what a creature leaves behind is for the player's side, unless it served the player.
		const auto* player = RE::PlayerCharacter::GetSingleton();
		if (!a_caster.IsDead() || Forms::GetKind(a_target) != Kind::kNone || a_caster.GetCommandingActor().get() == player)
			return false;
		return a_target.IsPlayerRef() || a_target.IsPlayerTeammate() || a_target.GetCommandingActor().get() == player;
	}

	void ForEachActor(const std::function<void(RE::Actor&)>& a_visit)
	{
		if (auto* player = RE::PlayerCharacter::GetSingleton(); player && player->Is3DLoaded())
			a_visit(*player);
		auto* lists = RE::ProcessLists::GetSingleton();
		if (!lists)
			return;
		// A copy: a hit may kill or summon.
		std::vector<RE::NiPointer<RE::Actor>> actors;
		actors.reserve(lists->highActorHandles.size());
		for (const auto& handle : lists->highActorHandles) {
			if (auto actor = handle.get(); actor && !actor->IsPlayerRef() && actor->Is3DLoaded())
				actors.push_back(std::move(actor));
		}
		for (const auto& actor : actors)
			a_visit(*actor);
	}

	std::optional<RE::NiPoint3> StepAlongFloor(const RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction, float a_distance)
	{
		constexpr float    kWalkable = 0.6f;
		const RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
		const auto         start = a_from + up * kStepHeight;
		const auto         end = start + a_direction * a_distance;
		if (a_distance > 0.0f) {
			const auto wall = CastRay(a_cell, start, end + a_direction * 12.0f);
			if (wall && wall->steepness < kWalkable)
				return std::nullopt;
		}
		// From above the highest step, but not through a low ceiling.
		const auto floor = CastRay(a_cell, end + up * (a_distance > 0.0f ? kStepHeight * 0.5f : 0.0f), end - up * (kStepHeight + kDropHeight));
		return floor && floor->steepness >= kWalkable ? std::optional(floor->position) : std::nullopt;
	}

	bool IsWayClear(const RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
	{
		return !CastRay(a_cell, a_from, a_to);
	}

	void ApplyGloom(RE::Actor& a_caster, RE::Actor& a_target)
	{
		auto* spell = Forms::Get<RE::SpellItem>(FormIDs::SP_Gloom);
		if (!spell || !CanBeHit(a_target) || Gameplay::IsBurning(a_caster) || Sunlight::HasAura(a_target))
			return;
		// The game would let the Gloom of every caster run beside the others: it never replaces an effect by one of the same spell.
		if (auto* target = a_target.AsMagicTarget()) {
			target->VisitActiveEffects([&](RE::ActiveEffect* a_effect) {
				if (a_effect && a_effect->spell == spell)
					a_effect->Dispel(true);
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
		Gameplay::Hit(&a_caster, a_target, *spell);
	}

	void EndEclipse(RE::FormID a_caster)
	{
		std::erase_if(eclipses, [&](const Eclipse& a_eclipse) { return a_eclipse.casterID == a_caster; });
	}

	bool IsSunSpellNear(const RE::NiPoint3& a_place, float a_distance)
	{
		bool found = false;
		ForEachProjectile([&](RE::Projectile& a_projectile) {
			const auto& data = a_projectile.GetProjectileRuntimeData();
			// A spell, a sun arrow, or any arrow from Auriel's Bow.
			const auto isSun = [](const RE::TESForm* a_form, RE::Actor* a_shooter) { return Sunlight::GetDamage(a_form, a_shooter) > 0.0f; };
			const auto shooter = data.shooter.get();
			auto*      wielder = shooter ? shooter->As<RE::Actor>() : nullptr;
			if (found || !(isSun(data.spell, nullptr) || isSun(data.explosion, nullptr) || isSun(data.weaponSource, wielder)))
				return;
			// Its way of the last moment, too: a fast one is past the place before the next look.
			constexpr float kLookBack = 0.06f;
			const auto      end = a_projectile.GetPosition();
			const auto      way = data.linearVelocity * -kLookBack;
			const float     square = way.Dot(way);
			const float     share = square > 1.0f ? std::clamp((a_place - end).Dot(way) / square, 0.0f, 1.0f) : 0.0f;
			found = (end + way * share).GetDistance(a_place) < a_distance;
		});
		return found;
	}

	void PutOutLight(RE::Actor& a_actor)
	{
		if (Settings::IsDiagnosing() && Gameplay::HasLight(a_actor))
			Note("The light of {} goes out", Describe(&a_actor));
		if (const auto* torch = GetTorch(a_actor)) {
			if (auto* equipment = RE::ActorEquipManager::GetSingleton())
				equipment->UnequipObject(&a_actor, const_cast<RE::TESObjectLIGH*>(torch));
		}
		if (auto* target = a_actor.AsMagicTarget()) {
			target->VisitActiveEffects([](RE::ActiveEffect* a_effect) {
				if (a_effect && IsLight(a_effect->GetBaseObject()))
					a_effect->Dispel(true);
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
	}

	bool TryGrasping(RE::FormID a_target)
	{
		return grasping.Try(a_target, now, kGraspingInterval);
	}

	void StartBreath(RE::Actor& a_caster)
	{
		static const RE::BSFixedString headNode = "NPC Head [Head]";
		const auto*  head = a_caster.GetNodeByName(headNode);
		const auto   mouth = head ? head->world.translate : GetCenter(a_caster);
		RE::NiPoint3 direction = GetForward(a_caster);
		if (const auto target = a_caster.GetActorRuntimeData().currentCombatTarget.get()) {
			auto way = GetCenter(*target) - mouth;
			if (const float length = way.Length(); length > 1.0f && direction.Dot(way / length) > 0.5f)
				direction = way / length;
		}
		breaths.push_back({ mouth, direction });
		Note("Breath of {}", Describe(&a_caster));
	}

	void StartRing(RE::Actor& a_caster)
	{
		// She may hover; the ring runs along the floor.
		const auto place = a_caster.GetPosition();
		Note("Cast Out of {}", Describe(&a_caster));
		rings.push_back({ StepAlongFloor(a_caster.GetParentCell(), place, {}, 0.0f).value_or(place) });
	}

	void StartCollapse(RE::Actor& a_caster, const RE::NiPoint3& a_center, float a_size, float a_damage)
	{
		implosions.push_back({ a_center, a_size });
		Note("Collapse of {}: {:.0f} damage", Describe(&a_caster), a_damage);
		auto* spell = Forms::Get<RE::SpellItem>(FormIDs::SP_Collapse);
		if (!spell)
			return;
		ForEachActor([&](RE::Actor& a_target) {
			const auto center = GetCenter(a_target);
			if (center.GetDistance(a_center) > kCollapseRange || !CanBeHit(a_target) || !IsVictim(a_caster, a_target) || !IsWayClear(a_caster.GetParentCell(), a_center, center))
				return;
			if (collapses.Try(a_target.GetFormID(), now, kCollapseInterval))
				Gameplay::Hit(&a_caster, a_target, *spell, a_damage);
		});
	}

	void StartPool(RE::Actor& a_caster, const RE::NiPoint3& a_center, bool a_drawn)
	{
		Pool pool;
		pool.caster = a_caster.GetHandle();
		pool.center = a_center;
		pool.drawn = a_drawn;
		pools.push_back(pool);
		Note("Pool of {}{}", Describe(&a_caster), a_drawn ? ", an arrow" : "");
	}

	float GetEclipse(RE::FormID a_caster)
	{
		float strongest = 0.0f;
		for (const auto& eclipse : eclipses) {
			if (eclipse.casterID == a_caster)
				strongest = std::max(strongest, GetEclipseShare(eclipse.age, kEclipseGathered));
		}
		return strongest;
	}

	void Update(float a_frameTime, Visuals::Frame& a_frame)
	{
		now += a_frameTime;
		if (const auto* current = GetPlace(); std::exchange(playerPlace, current) != current)
			DropAttacks();
		grasping.Prune(now, kGraspingInterval);
		collapses.Prune(now, kCollapseInterval);

		std::erase_if(serpents, [&](Serpent& a_serpent) {
			if (!Move(a_serpent, a_frameTime))
				return true;
			a_frame.shapes.push_back(Shapes::Serpent(a_serpent.trail, a_serpent.age, a_serpent.fade));
			return false;
		});
		std::erase_if(suns, [&](Sun& a_sun) {
			if (!Move(a_sun, a_frameTime))
				return true;
			auto shape = Shapes::Sun(ToPoint(a_sun.position), a_sun.age / kSunTime, a_sun.collapse);
			Shrink(shape, a_sun.fade);
			a_frame.shapes.push_back(shape);
			return false;
		});
		std::erase_if(pools, [&](Pool& a_pool) {
			if (!Move(a_pool, a_frameTime))
				return true;
			if (a_pool.drawn)
				a_frame.shapes.push_back(DrawPool(a_pool));
			return false;
		});
		Play(breaths, a_frameTime, kBreathTime, a_frame, [](const Breath& a_breath, float a_progress) { return Shapes::Breath(ToPoint(a_breath.mouth), ToPoint(a_breath.direction), a_progress); });
		Play(rings, a_frameTime, kPushTime, a_frame, [](const Ring& a_ring, float a_progress) { return Shapes::Ring(ToPoint(a_ring.center), a_progress); });
		Play(implosions, a_frameTime, kImplosionTime, a_frame, [](const Implosion& a_implosion, float a_progress) { return Shapes::Implosion(ToPoint(a_implosion.center), a_implosion.size, a_progress); });

		std::erase_if(eclipses, [&](Eclipse& a_eclipse) {
			const auto caster = GetCaster(a_eclipse.caster);
			a_eclipse.age += a_frameTime;
			if (!caster || caster->IsDead() || a_eclipse.age >= kEclipseTime)
				return true;
			if (Forms::GetKind(*caster) == Kind::kNone)
				a_frame.shapes.push_back(DrawEclipse(*caster, GetEclipseShare(a_eclipse.age, 0.0f)));
			return false;
		});

		WatchProjectiles(a_frameTime);
		for (const auto& [id, lance] : lances)
			a_frame.shapes.push_back(Shapes::Lance(ToPoint(lance.tip), ToPoint(lance.direction), lance.fade));
		UpdateGloom(a_frameTime, a_frame);
	}

	void Reset()
	{
		now = 0.0;
		playerPlace = nullptr;
		DropAttacks();
		gloom.clear();
		landedArrows.clear();
		grasping.Clear();
		collapses.Clear();
	}
}

namespace Terrors::Gameplay
{
	using namespace Attacks;

	void Hit(RE::Actor* a_caster, RE::Actor& a_target, RE::SpellItem& a_spell, float a_magnitude)
	{
		if (!a_caster || !CanBeHit(a_target))
			return;
		auto* caster = a_caster->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
		if (!caster)
			return;
		caster->CastSpellImmediate(&a_spell, false, &a_target, 1.0f, false, a_magnitude, nullptr);
		Note("  {} hits {} with spell {:03X}, {:.1f}", Describe(a_caster), Describe(&a_target), a_spell.GetFormID() & 0xFFF, a_magnitude);
		if (&a_spell == Forms::Get(FormIDs::SP_Gloom))
			gloom[a_target.GetFormID()].until = Now() + kGloomTime;
	}

	void StartSerpent(RE::Actor& a_caster, const RE::NiPoint3& a_from, const RE::NiPoint3& a_direction, RE::SpellItem& a_spell)
	{
		const auto direction = Flatten(a_direction);
		const auto floor = StepAlongFloor(a_caster.GetParentCell(), a_from, direction, 1.0f);
		Note("Serpent of {}{}", Describe(&a_caster), floor ? "" : ": no floor to run on");
		if (!floor)
			return;
		Serpent serpent;
		serpent.caster = a_caster.GetHandle();
		serpent.spell = &a_spell;
		serpent.direction = direction;
		serpent.trail.push_back(ToPoint(*floor));
		serpents.push_back(std::move(serpent));
	}

	void StartEclipse(RE::Actor& a_caster)
	{
		eclipses.push_back({ a_caster.GetHandle(), a_caster.GetFormID() });
		Note("Eclipse of {}", Describe(&a_caster));
		const auto center = a_caster.GetPosition();
		ForEachActor([&](RE::Actor& a_target) {
			if (a_target.GetPosition().GetDistance(center) > kEclipseRange || !CanBeHit(a_target) || !IsEnemy(a_caster, a_target))
				return;
			PutOutLight(a_target);
			ApplyGloom(a_caster, a_target);
		});
		ForEachProjectile([&](RE::Projectile& a_projectile) {
			if (IsLight(a_projectile.GetProjectileRuntimeData().spell) && a_projectile.GetPosition().GetDistance(center) <= kEclipseRange)
				a_projectile.Kill();
		});
	}

	void StartSun(RE::Actor& a_caster, RE::Actor* a_target, float a_damage)
	{
		Sun        sun;
		const auto direction = GetAim(a_caster);
		const auto center = GetCenter(a_caster);
		sun.caster = a_caster.GetHandle();
		if (a_target)
			sun.target = a_target->GetHandle();
		sun.direction = direction;
		sun.position = center + direction * 90.0f;
		if (!IsWayClear(a_caster.GetParentCell(), center, sun.position))
			sun.position = center;
		sun.damage = a_damage;
		suns.push_back(sun);
		Note("Sun of {}: {:.0f} damage", Describe(&a_caster), a_damage);
	}

	bool HasLight(RE::Actor& a_actor)
	{
		if (GetTorch(a_actor) || Sunlight::HasAura(a_actor))
			return true;
		bool  lit = false;
		auto* target = a_actor.AsMagicTarget();
		if (!target)
			return false;
		target->VisitActiveEffects([&](RE::ActiveEffect* a_effect) {
			if (!a_effect || !IsLight(a_effect->GetBaseObject()) || a_effect->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled))
				return RE::BSContainer::ForEachResult::kContinue;
			lit = true;
			return RE::BSContainer::ForEachResult::kStop;
		});
		return lit;
	}
}
