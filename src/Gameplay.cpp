#include "Gameplay.h"

#include "Attacks.h"
#include "FormIDs.h"
#include "Shapes.h"
#include "Sunlight.h"

namespace Terrors::Gameplay
{
	using namespace Attacks;
	using namespace Rules;

	namespace
	{
		constexpr auto  kAwake = RE::ActorValue::kVariable01;
		constexpr auto  kFeedings = RE::ActorValue::kVariable05;
		constexpr auto  kBits = RE::ActorValue::kVariable06;
		constexpr auto  kDevours = RE::ActorValue::kVariable07;
		constexpr float kLongDead = 1000.0f;
		constexpr float kWakeRange = 500.0f;
		constexpr float kWakeRangeSneaking = 250.0f;
		constexpr float kRiseTime = 3.0f;         // Of the 6 seconds of the animation: then the body is out of the pool
		constexpr float kGrowTime = 0.6f;         // After it: until its darkness is whole
		constexpr float kSinkTime = 0.4f;         // In death, before the pool
		constexpr float kBurialDepth = 300.0f;
		constexpr float kPassageBehind = 110.0f;
		constexpr float kPassageMaxSpeed = 900.0f;
		constexpr float kForgetTime = 5.0f;
		constexpr float kOfferTime = 3.0f;

		struct Event
		{
			enum class Type : std::uint8_t
			{
				kHit,
				kCast,
				kDeath,
				kReset
			};

			Type       type = Type::kHit;
			RE::FormID actor = 0;  // Who was hit, cast, died or was reset
			RE::FormID cause = 0;
			RE::FormID source = 0;
			bool       blocked = false;
		};

		std::mutex         eventLock;
		std::vector<Event> pendingEvents;

		/** @brief Events come from any thread: they are only written down here. */
		void Queue(const Event& a_event)
		{
			constexpr std::size_t kMaxEvents = 512;
			const std::scoped_lock lock(eventLock);
			if (pendingEvents.size() < kMaxEvents)
				pendingEvents.push_back(a_event);
			else if (static bool reported = false; !std::exchange(reported, true))
				logger::warn("More than {} events in one frame: the rest of them is lost", kMaxEvents);
		}

		/** @brief Asked before an event is written down: a cell that resets reports every single object in it. */
		bool IsOurs(const RE::TESObjectREFR& a_ref)
		{
			const auto* actor = a_ref.As<RE::Actor>();
			return actor && Forms::GetKind(*actor) != Kind::kNone;
		}

		class Sinks :
			public RE::BSTEventSink<RE::TESHitEvent>,
			public RE::BSTEventSink<RE::TESSpellCastEvent>,
			public RE::BSTEventSink<RE::TESDeathEvent>,
			public RE::BSTEventSink<RE::TESResetEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				// Everybody else's battles would fill the queue, above all while the player is not updated and nothing empties it.
				if (a_event && a_event->target && a_event->cause && (IsOurs(*a_event->target) || IsOurs(*a_event->cause) || a_event->cause->IsPlayerRef()))
					Queue({ Event::Type::kHit, a_event->target->GetFormID(), a_event->cause->GetFormID(), a_event->source, a_event->flags.any(RE::TESHitEvent::Flag::kHitBlocked) });
				return RE::BSEventNotifyControl::kContinue;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
			{
				if (a_event && a_event->object && IsOurs(*a_event->object))
					Queue({ Event::Type::kCast, a_event->object->GetFormID(), 0, a_event->spell });
				return RE::BSEventNotifyControl::kContinue;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
			{
				if (a_event && a_event->actorDying && IsOurs(*a_event->actorDying))
					Queue({ Event::Type::kDeath, a_event->actorDying->GetFormID() });
				return RE::BSEventNotifyControl::kContinue;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESResetEvent* a_event, RE::BSTEventSource<RE::TESResetEvent>*) override
			{
				if (a_event && a_event->object && IsOurs(*a_event->object))
					Queue({ Event::Type::kReset, a_event->object->GetFormID() });
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		/** @brief One of a Maiden's special spells, from the offer until it goes off. */
		struct Casting
		{
			Special         special = Special::kNone;
			float           age = 0.0f;
			float           windup = -1.0f;    // Negative until she begins
			bool            driven = false;    // The AI did not take the offer: the DLL plays the cast itself
			float           recovery = -1.0f;  // After a driven cast, until the graph may leave its loop
			RE::ActorHandle mote;
		};

		struct Creature
		{
			Kind            kind = Kind::kNone;
			Tier            tier = Tier::kNone;
			double          seen = 0.0;
			bool            dead = false;
			float           deathAge = 0.0f;
			RE::NiPoint3    deathPlace;
			std::uint32_t   attackState = 0;
			bool            inCombat = false;
			// Husk
			bool            asleep = false;
			float           riseAge = kLongDead;
			RE::NiPoint3    risePlace;
			float           inhale = 0.0f;
			bool            exhaled = false;
			double          lastBreath = -kLongDead;
			float           bladeHit = 0.0f;
			// All
			float           burning = 0.0f;  // Seconds left without its darkness
			bool            burntToDeath = false;
			float           passage = -1.0f;
			float           passageHealth = 0.0f;
			RE::NiPoint3    passagePlace;
			// Maiden
			MaidenPlan      plan;
			float           pushAge = -1.0f;  // Not negative: she is about to push
			double          nextPush = 0.0;
			Casting         casting;
			// Mote
			bool            collapsed = false;
		};

		std::unordered_map<RE::FormID, Creature> creatures;
		std::unordered_map<RE::FormID, bool>     staggering;
		Cooldowns                                staggers;
		Cooldowns                                spellHits;
		const RE::TESForm*                       ambushFurniture = nullptr;
		std::uint32_t                            playerAttackState = 0;
		double                                   lastRingSerpent = -kLongDead;
		float                                    night = 0.0f;
		float                                    dawn = 0.0f;  // Seconds that sunlight still keeps the night open
		Cooldowns                                sunHits;

		// The values kept on a creature

		float GetValue(RE::Actor& a_actor, RE::ActorValue a_value)
		{
			const auto* values = a_actor.AsActorValueOwner();
			return values ? values->GetActorValue(a_value) : 0.0f;
		}

		void SetValue(RE::Actor& a_actor, RE::ActorValue a_value, float a_number)
		{
			if (auto* values = a_actor.AsActorValueOwner())
				values->SetActorValue(a_value, a_number);
		}

		std::uint32_t GetNumber(RE::Actor& a_actor, RE::ActorValue a_value)
		{
			const float number = GetValue(a_actor, a_value);
			return number > 0.0f ? static_cast<std::uint32_t>(number + 0.5f) : 0;
		}

		void AddBits(RE::Actor& a_actor, std::uint32_t a_bits)
		{
			SetValue(a_actor, kBits, static_cast<float>(GetNumber(a_actor, kBits) | a_bits));
		}

		void RemoveBits(RE::Actor& a_actor, std::uint32_t a_bits)
		{
			SetValue(a_actor, kBits, static_cast<float>(GetNumber(a_actor, kBits) & ~a_bits));
		}

		float GetHealthShare(RE::Actor& a_actor)
		{
			const float full = a_actor.GetActorValueMax(RE::ActorValue::kHealth);
			return full > 0.0f ? std::clamp(GetValue(a_actor, RE::ActorValue::kHealth) / full, 0.0f, 1.0f) : 0.0f;
		}

		// Common questions

		Visuals::Point ToPoint(const RE::NiPoint3& a_point)
		{
			return { a_point.x, a_point.y, a_point.z };
		}

		RE::HighProcessData* GetHighProcess(RE::Actor& a_actor)
		{
			auto* process = a_actor.GetActorRuntimeData().currentProcess;
			return process ? process->high : nullptr;
		}

		RE::NiPointer<RE::Actor> GetTarget(RE::Actor& a_actor)
		{
			auto target = a_actor.GetActorRuntimeData().currentCombatTarget.get();
			return target && !target->IsDead() && target->Is3DLoaded() ? target : nullptr;
		}

		/** @brief Raised by a spell: it has already died once, and fights for its new master. */
		bool IsRaised(RE::Actor& a_actor)
		{
			const auto* state = a_actor.AsActorState();
			return a_actor.IsCommandedActor() || (state && state->IsReanimated());
		}

		bool IsAnyOf(RE::FormID a_form, std::initializer_list<RE::FormID> a_ours)
		{
			return a_form && std::ranges::any_of(a_ours, [&](RE::FormID a_localID) {
				const auto* form = Forms::Get(a_localID);
				return form && form->GetFormID() == a_form;
			});
		}

		bool IsBreath(RE::FormID a_spell)
		{
			return IsAnyOf(a_spell, { FormIDs::SP_LastBreath1, FormIDs::SP_LastBreath2, FormIDs::SP_LastBreath3 });
		}

		/** @brief The attack whose swing lands in this frame, or null. */
		const RE::BGSAttackData* GetLandedAttack(RE::Actor& a_actor, std::uint32_t& a_state)
		{
			const auto* state = a_actor.AsActorState();
			const auto  current = state ? static_cast<std::uint32_t>(state->GetAttackState()) : 0;
			const bool  landed = HasLanded(std::exchange(a_state, current), current);
			auto*       process = landed ? GetHighProcess(a_actor) : nullptr;
			return process ? process->attackData.get() : nullptr;
		}

		bool IsHeavy(const RE::BGSAttackData& a_attack)
		{
			return a_attack.data.flags.any(RE::AttackData::AttackFlag::kPowerAttack) && !a_attack.data.flags.any(RE::AttackData::AttackFlag::kBashAttack);
		}

		bool WearsWeddingBand(RE::Actor& a_actor)
		{
			const auto* ring = Forms::Get(FormIDs::RG_Wedding);
			return ring && a_actor.GetWornArmor(ring->GetFormID(), true);
		}

		void Wake(RE::Actor& a_actor, Creature& a_creature)
		{
			Note("{} wakes", Describe(&a_actor));
			a_creature.asleep = false;
			a_creature.riseAge = 0.0f;
			SetValue(a_actor, kAwake, 1.0f);
			SetValue(a_actor, RE::ActorValue::kAggression, 2.0f);
			// What the game's own ambush script does.
			if (auto* furniture = a_actor.GetLinkedRef(nullptr))
				furniture->ActivateRef(&a_actor, 0, nullptr, 0, false);
			a_actor.EvaluatePackage();
		}

		RE::TESObjectREFR* GetAmbush(RE::Actor& a_actor)
		{
			auto* linked = a_actor.GetLinkedRef(nullptr);
			return linked && ambushFurniture && linked->GetBaseObject() == ambushFurniture ? linked : nullptr;
		}

		/** @brief Ends a Black Passage. */
		void Surface(RE::Actor& a_king, const RE::NiPoint3& a_place)
		{
			a_king.SetPosition(a_place, true);
			a_king.SetAlpha(1.0f);
			a_king.EnableAI(true);
			RemoveBits(a_king, kBuried);
		}

		/** @brief Out of a passage that a save or a door cut off. */
		void DigOut(RE::Actor& a_king)
		{
			if (GetNumber(a_king, kBits) & kBuried)
				Surface(a_king, a_king.GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, kBurialDepth });
		}

		/** @brief A creature whose cell was reset, or that came back to life in another way, starts over. */
		void StartOver(RE::Actor& a_actor)
		{
			DigOut(a_actor);  // A reset neither moves nor wakes a King who is still alive
			SetValue(a_actor, kFeedings, 0.0f);
			SetValue(a_actor, kBits, 0.0f);
			SetValue(a_actor, kDevours, 0.0f);
			if (GetAmbush(a_actor)) {
				SetValue(a_actor, kAwake, 0.0f);
				SetValue(a_actor, RE::ActorValue::kAggression, 0.0f);
				a_actor.EvaluatePackage();
			}
		}

		/** @brief Begins one of the race's own attacks, which the AI would not choose now. */
		bool StartAttack(RE::Actor& a_actor, const RE::BSFixedString& a_event)
		{
			const auto* race = a_actor.GetRace();
			auto*       process = GetHighProcess(a_actor);
			if (!race || !race->attackDataMap || !process)
				return false;
			const auto& attacks = race->attackDataMap->attackDataMap;
			const auto  attack = attacks.find(a_event);
			if (attack == attacks.end() || !attack->second)
				return false;
			process->attackData = attack->second;
			return a_actor.NotifyAnimationGraph(a_event);
		}

		// Black Passage

		/** @brief Lets him swing at once: the race's own heavy chop for his weapon. */
		void Chop(RE::Actor& a_king)
		{
			const auto* held = a_king.GetEquippedObject(false);
			const auto* weapon = held ? held->As<RE::TESObjectWEAP>() : nullptr;
			if (weapon)
				StartAttack(a_king, weapon->GetWeaponType() == RE::WEAPON_TYPE::kTwoHandAxe ? "attackStart2HMPowerChop" : "attackStartGSChop");
		}

		void StartPassage(RE::Actor& a_king, Creature& a_creature, std::uint32_t a_bits)
		{
			AddBits(a_king, a_bits | kBuried);
			Note("Passage of {} at {:.0f}% health", Describe(&a_king), GetHealthShare(a_king) * 100.0f);
			a_creature.passage = 0.0f;
			a_creature.passagePlace = a_king.GetPosition();
			a_creature.passageHealth = GetValue(a_king, RE::ActorValue::kHealth);
			a_king.InterruptCast(false);
			a_king.EnableAI(false);
			a_king.SetAlpha(0.0f);
		}

		void UpdatePassage(RE::Actor& a_king, Creature& a_creature, float a_frameTime)
		{
			a_creature.passage += a_frameTime;
			const auto* player = RE::PlayerCharacter::GetSingleton();
			const bool  isFound = IsSunSpellNear(a_creature.passagePlace, kSunReach * 0.6f) ||
			                     (player && player->GetPosition().GetDistance(a_creature.passagePlace) < kSunReach && Sunlight::HasAura(*RE::PlayerCharacter::GetSingleton()));
			if (isFound) {
				Note("Sunlight drives {} out of the floor", Describe(&a_king));
				a_creature.passage = -1.0f;
				a_creature.burning = kBurnTime;
				dawn = kDawnTime;
				Surface(a_king, a_creature.passagePlace);
				a_king.NotifyAnimationGraph("staggerStart");
				return;
			}
			auto&      place = a_creature.passagePlace;
			const auto target = GetTarget(a_king);
			if (target) {
				// Behind him as he stands, wherever he has turned to.
				auto way = target->GetPosition() - GetForward(*target) * kPassageBehind - place;
				way.z = 0.0f;
				const float left = std::max(kPassageTime - 0.2f - a_creature.passage, 0.05f);
				float       distance = std::min(way.Length(), std::min(way.Length() / left, kPassageMaxSpeed) * a_frameTime);
				if (way.Length() > 1.0f)
					way /= way.Length();
				while (distance > 0.0f) {
					const auto next = StepAlongFloor(a_king.GetParentCell(), place, way, std::min(distance, kTrailSpacing));
					if (!next)
						break;
					place = *next;
					distance -= kTrailSpacing;
				}
			}
			if (a_creature.passage >= kPassageTime) {
				a_creature.passage = -1.0f;
				Surface(a_king, place);
				Note("{} comes up {:.0f} units from {}", Describe(&a_king), target ? target->GetPosition().GetDistance(place) : 0.0f, Describe(target.get()));
				if (const float lost = a_creature.passageHealth - GetValue(a_king, RE::ActorValue::kHealth); lost > 0.0f)
					a_king.AsActorValueOwner()->RestoreActorValue(RE::ActorValue::kHealth, lost);
				if (target) {
					const auto way = target->GetPosition() - place;
					a_king.SetHeading(std::atan2(way.x, way.y));
				}
				Chop(a_king);
				return;
			}
			// Under the floor his body blocks nobody and nothing reaches him.
			a_king.SetPosition(place - RE::NiPoint3{ 0.0f, 0.0f, kBurialDepth }, true);
		}

		// The Maiden's spells

		RE::SpellItem* GetSpell(Special a_special)
		{
			switch (a_special) {
			case Special::kEclipse:
				return Forms::Get<RE::SpellItem>(FormIDs::SP_EclipseCast);
			case Special::kFallenSun:
				return Forms::Get<RE::SpellItem>(FormIDs::SP_FallenSunCast);
			case Special::kDevour:
				return Forms::Get<RE::SpellItem>(FormIDs::SP_DevourCast);
			default:
				return nullptr;
			}
		}

		RE::NiPointer<RE::Actor> FindMote(RE::Actor& a_maiden)
		{
			RE::NiPointer<RE::Actor> nearest;
			float                    distance = kDevourRange;
			for (const auto& [id, creature] : creatures) {
				if (creature.kind != Kind::kMote || creature.dead)
					continue;
				auto* mote = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!mote || !mote->Is3DLoaded() || mote->IsDead() || mote->IsHostileToActor(&a_maiden))
					continue;
				if (const float current = mote->GetPosition().GetDistance(a_maiden.GetPosition()); current < distance) {
					distance = current;
					nearest.reset(mote);
				}
			}
			return nearest;
		}

		void EndCasting(RE::Actor& a_maiden, Creature& a_creature)
		{
			if (auto* spell = GetSpell(a_creature.casting.special))
				a_maiden.RemoveSpell(spell);
			a_creature.casting = {};
		}

		/** @brief The spell has no effect of its own: this is it. */
		void Fire(RE::Actor& a_maiden, Creature& a_creature)
		{
			const auto special = a_creature.casting.special;
			Note("{} fires special {} at {:.0f}% health{}", Describe(&a_maiden), static_cast<int>(special), GetHealthShare(a_maiden) * 100.0f, a_creature.casting.driven ? ", driven" : "");
			switch (special) {
			case Special::kEclipse:
				StartEclipse(a_maiden);
				break;
			case Special::kFallenSun:
				AddBits(a_maiden, kSunUsed);
				StartSun(a_maiden, GetTarget(a_maiden).get(), a_creature.tier == Tier::kQueen ? 140.0f : 80.0f);
				break;
			case Special::kDevour:
				if (const auto mote = a_creature.casting.mote.get(); mote && !mote->IsDead()) {
					const float heal = GetDevourHeal(GetNumber(*mote, kFeedings)) * a_maiden.GetActorValueMax(RE::ActorValue::kHealth);
					a_maiden.AsActorValueOwner()->RestoreActorValue(RE::ActorValue::kHealth, heal);
					AddBits(*mote, kDevoured);
					mote->KillImmediate();
				}
				break;
			default:
				break;
			}
			a_creature.plan.Fired(special, Now());
			SetValue(a_maiden, kDevours, static_cast<float>(a_creature.plan.GetDevours()));
		}

		void Interrupt(RE::Actor& a_maiden, Creature& a_creature)
		{
			Note("{} loses special {}, wind-up {:.1f}, age {:.1f}", Describe(&a_maiden), static_cast<int>(a_creature.casting.special), a_creature.casting.windup, a_creature.casting.age);
			if (a_creature.casting.windup >= 0.0f) {
				if (a_creature.casting.driven)
					a_maiden.NotifyAnimationGraph("Spell_Interrupt");
				else
					a_maiden.InterruptCast(false);
			}
			a_creature.plan.Failed(a_creature.casting.special, Now());
			EndCasting(a_maiden, a_creature);
		}

		bool IsBusy(RE::Actor& a_maiden)
		{
			bool casting = false;
			a_maiden.GetGraphVariableBool("IsCasting", casting);
			return casting || a_maiden.IsAttacking() || a_maiden.IsStaggering() || a_maiden.IsBlocking() || !a_maiden.AsActorState()->IsWeaponDrawn();
		}

		void UpdateCasting(RE::Actor& a_maiden, Creature& a_creature, float a_frameTime)
		{
			auto& casting = a_creature.casting;
			auto* spell = GetSpell(casting.special);
			if (casting.recovery >= 0.0f) {
				casting.recovery -= a_frameTime;
				if (casting.recovery < 0.0f) {
					a_maiden.NotifyAnimationGraph("Spell_Interrupt");
					EndCasting(a_maiden, a_creature);
				}
				return;
			}
			casting.age += a_frameTime;
			const auto mote = casting.mote.get();
			const bool moteLost = casting.special == Special::kDevour && (!mote || mote->IsDead() || mote->GetPosition().GetDistance(a_maiden.GetPosition()) > kDevourRange * 1.5f);
			const bool begun = casting.windup >= 0.0f;
			if (!spell || moteLost || !a_creature.inCombat || (begun && a_maiden.IsStaggering()) || casting.age > 12.0f) {
				Interrupt(a_maiden, a_creature);
				return;
			}
			if (!begun) {
				if (a_maiden.IsCasting(spell)) {
					casting.windup = 0.0f;
				} else if (casting.age > kOfferTime && !IsBusy(a_maiden) && a_maiden.NotifyAnimationGraph("Spell_SelfFF_Start")) {
					casting.windup = 0.0f;
					casting.driven = true;
				}
				return;
			}
			casting.windup += a_frameTime;
			if (casting.driven && casting.windup >= kWindup) {
				a_maiden.NotifyAnimationGraph("Spell_Release");
				Fire(a_maiden, a_creature);
				casting.recovery = 0.4f;
			} else if (!casting.driven && casting.windup > 0.5f && !a_maiden.IsCasting(spell)) {
				// Over without the game saying that it went off. The event may still be on its way in this frame's queue, so not at once.
				if (casting.windup > kWindup + 1.5f)
					Interrupt(a_maiden, a_creature);
			}
		}

		void OnMaidenCast(RE::Actor& a_maiden, Creature& a_creature, RE::FormID a_spell)
		{
			const auto* spell = GetSpell(a_creature.casting.special);
			if (!spell || spell->GetFormID() != a_spell || a_creature.casting.driven)
				return;
			Fire(a_maiden, a_creature);
			EndCasting(a_maiden, a_creature);
		}

		// Death

		void Die(RE::Actor& a_actor, Creature& a_creature, bool a_witnessed)
		{
			a_creature.dead = true;
			a_creature.deathAge = a_witnessed ? 0.0f : kLongDead;
			a_creature.collapsed = !a_witnessed;
			a_creature.asleep = false;
			a_creature.burntToDeath = a_creature.burning > 0.0f;
			const auto bits = GetNumber(a_actor, kBits);
			Note("{} dies{}", Describe(&a_actor), a_witnessed ? "" : ", unseen");
			if (a_creature.passage >= 0.0f)
				Surface(a_actor, a_creature.passagePlace);
			else
				DigOut(a_actor);
			a_creature.passage = -1.0f;
			a_creature.deathPlace = a_creature.kind == Kind::kMote ? GetCenter(a_actor) : a_actor.GetPosition();
			if (a_creature.kind == Kind::kMaiden)
				EndCasting(a_actor, a_creature);
			if (a_witnessed && a_creature.kind == Kind::kHusk && !a_creature.burntToDeath)
				StartPool(a_actor, a_creature.deathPlace, false);
			// A raised creature dies again, or a save was loaded beside the body. A Mote whose ember is still to come is not done yet.
			if ((bits & kDeathHandled) && !(bits & kOwesEmber))
				return;
			AddBits(a_actor, kDeathHandled);
			Items::OnDeath(a_actor, a_creature.tier, (bits & kDevoured) != 0);
		}

		void UpdateDead(RE::Actor& a_actor, Creature& a_creature, float a_frameTime, Visuals::ActorLook& a_look)
		{
			a_creature.deathAge += a_frameTime;
			const float age = a_creature.deathAge;
			switch (a_creature.kind) {
			case Kind::kHusk:
				if (age < kSinkTime) {
					a_look.sizeScale = 1.0f - Ramp(0.0f, kSinkTime, age);
				} else if (const float size = Envelope(age - kSinkTime, 0.3f, 0.7f, kPoolTime - kSinkTime); size > 0.0f && !a_creature.burntToDeath) {
					a_look.isPool = true;
					a_look.poolCenter = ToPoint(a_creature.deathPlace);
					a_look.poolSize = size;
				} else {
					a_look.undrawn = true;
				}
				break;
			case Kind::kMaiden:
				a_look.sizeScale = 1.0f - Ramp(0.0f, 1.2f, age);
				a_look.undrawn = a_look.sizeScale <= 0.0f;
				break;
			case Kind::kMote:
				if ((GetNumber(a_actor, kBits) & kDevoured) || a_creature.collapsed) {
					a_look.sizeScale = 1.0f - Ramp(0.0f, 0.3f, age);
					a_look.undrawn = a_creature.collapsed || a_look.sizeScale <= 0.0f;
				} else {
					const auto  feedings = GetNumber(a_actor, kFeedings);
					const float size = 1.0f + 0.25f * static_cast<float>(feedings);
					a_look.sizeScale = size;
					a_look.feedings = feedings;
					a_look.emberFlare = Ramp(0.0f, kCollapseDelay, age);
					if (age >= kCollapseDelay) {
						a_creature.collapsed = true;
						a_look.undrawn = true;
						if (const auto* node = a_actor.Get3D(false); node && node->world.translate.GetDistance(a_creature.deathPlace) < 500.0f)
							a_creature.deathPlace = GetCenter(a_actor);
						StartCollapse(a_actor, a_creature.deathPlace, 12.0f * size, GetCollapseDamage(a_creature.tier == Tier::kElderMote, feedings));
					}
				}
				break;
			default:
				break;
			}
		}

		// The living

		/** @brief Where an enchanted weapon's smoke runs: the longest side of the weapon's own bounds, from the hand to the tip. */
		void DrawBlade(RE::Actor& a_husk, const Creature& a_creature, Visuals::Frame& a_frame)
		{
			const auto* held = a_husk.GetEquippedObject(false);
			const auto* weapon = held ? held->As<RE::TESObjectWEAP>() : nullptr;
			const auto* state = a_husk.AsActorState();
			if (!weapon || !state || !state->IsWeaponDrawn())
				return;
			const auto* cold = Forms::Get<RE::BGSKeyword>(FormIDs::KW_Cold);
			const auto* poison = Forms::Get<RE::BGSKeyword>(FormIDs::KW_Poison);
			const bool  isPoison = poison && weapon->HasKeyword(poison);
			if (!isPoison && !(cold && weapon->HasKeyword(cold)))
				return;
			const auto& biped = a_husk.GetBiped();
			if (!biped)
				return;
			for (std::uint32_t slot = RE::BIPED_OBJECTS::kHandToHandMelee; slot <= RE::BIPED_OBJECTS::kCrossbow; ++slot) {
				const auto& object = biped->objects[slot];
				if (object.item != weapon || !object.partClone)
					continue;
				const auto&  low = weapon->boundData.boundMin;
				const auto&  high = weapon->boundData.boundMax;
				RE::NiPoint3 hilt{};
				RE::NiPoint3 tip{};
				const int    x = high.x - low.x;
				const int    y = high.y - low.y;
				const int    z = high.z - low.z;
				if (x > y && x > z) {
					hilt.x = low.x;
					tip.x = high.x;
				} else if (z > y) {
					hilt.z = low.z;
					tip.z = high.z;
				} else {
					hilt.y = low.y;
					tip.y = high.y;
				}
				if (weapon->GetWeaponType() != RE::WEAPON_TYPE::kBow) {
					// The bounds reach behind the hand; the smoke does not. The blade is the longer end.
					if (tip.Length() < hilt.Length())
						std::swap(hilt, tip);
					hilt = tip * 0.15f;
				}
				if (tip.GetDistance(hilt) < 10.0f)
					return;
				const auto& world = object.partClone->world;
				a_frame.shapes.push_back(Shapes::Blade(ToPoint(world * hilt), ToPoint(world * tip), isPoison, static_cast<float>(Now()), a_creature.bladeHit));
				return;
			}
		}

		void UpdateBreath(RE::Actor& a_husk, Creature& a_creature, float a_frameTime, Visuals::ActorLook& a_look)
		{
			auto* process = GetHighProcess(a_husk);
			if (!process)
				return;
			// Nobody staggers a target again so soon: the breath waits.
			if (const auto target = GetTarget(a_husk))
				process->voiceRecoveryTime = std::max(process->voiceRecoveryTime, staggers.GetRemaining(target->GetFormID(), Now(), kStaggerInterval));

			const auto* caster = a_husk.GetMagicCaster(RE::MagicSystem::CastingSource::kOther);
			const auto* shout = Forms::Get(FormIDs::SH_LastBreath);
			const bool  inhaling =
				(caster && caster->currentSpell && IsBreath(caster->currentSpell->GetFormID()) && caster->state.get() != RE::MagicCaster::State::kNone) ||
				(shout && process->currentShout == shout && process->voiceState.any(RE::VOICE_STATE::kRequest, RE::VOICE_STATE::kStart, RE::VOICE_STATE::kContinue, RE::VOICE_STATE::kPrecast));
			if (!inhaling) {
				a_creature.inhale = 0.0f;
				a_creature.exhaled = false;
				return;
			}
			if (a_creature.exhaled)
				return;
			a_creature.inhale += a_frameTime;
			const float drain = Ramp(0.0f, kInhaleTime, a_creature.inhale);
			a_look.reachScale = 1.0f + 1.0f * drain;
			a_look.strengthScale = 1.0f + 0.5f * drain;
		}

		void Exhale(RE::Actor& a_husk, Creature& a_creature)
		{
			// The game reports a shout once for each word it casts.
			if (Now() - a_creature.lastBreath < 2.0)
				return;
			a_creature.lastBreath = Now();
			a_creature.exhaled = true;
			StartBreath(a_husk);
		}

		void SendSerpent(RE::Actor& a_husk, Creature& a_creature)
		{
			if (a_creature.tier == Tier::kHusk)
				return;
			const auto target = GetTarget(a_husk);
			Note("Heavy attack of {}, {:.0f} units from {}", Describe(&a_husk), target ? target->GetPosition().GetDistance(a_husk.GetPosition()) : 0.0f, Describe(target.get()));
			auto*      spell = Forms::Get<RE::SpellItem>(a_creature.tier == Tier::kShadow ? FormIDs::SP_Serpent_Shadow : FormIDs::SP_Serpent_King);
			if (!target || !spell || target->GetPosition().GetDistance(a_husk.GetPosition()) > kSerpentRange || !TryGrasping(target->GetFormID()))
				return;
			const auto forward = GetForward(a_husk);
			auto       way = target->GetPosition() - a_husk.GetPosition();
			way.z = 0.0f;
			const float length = way.Length();
			const auto  direction = length > 1.0f && forward.Dot(way / length) > 0.5f ? way / length : forward;
			StartSerpent(a_husk, a_husk.GetPosition() + direction * 40.0f, direction, *spell);
		}

		void UpdateAmbush(RE::Actor& a_husk, Creature& a_creature)
		{
			const auto* furniture = GetAmbush(a_husk);
			const auto* player = RE::PlayerCharacter::GetSingleton();
			if (!furniture || !player)
				return;
			a_creature.risePlace = furniture->GetPosition();
			const auto  offset = player->GetPosition() - a_creature.risePlace;
			const float range = player->IsSneaking() ? kWakeRangeSneaking : kWakeRange;
			const RE::NiPoint3 up{ 0.0f, 0.0f, 80.0f };
			const bool  isNear = std::abs(offset.z) < 250.0f && std::hypot(offset.x, offset.y) < range && !player->IsDead();
			if (a_husk.IsInCombat() || (isNear && IsWayClear(a_husk.GetParentCell(), a_creature.risePlace + up, player->GetPosition() + up)))
				Wake(a_husk, a_creature);
		}

		void UpdateHusk(RE::Actor& a_husk, Creature& a_creature, float a_frameTime, Visuals::ActorLook& a_look, Visuals::Frame& a_frame)
		{
			if (a_creature.asleep)
				UpdateAmbush(a_husk, a_creature);
			if (a_creature.asleep) {
				a_look.undrawn = true;
				return;
			}
			if (a_creature.riseAge < kRiseTime) {
				a_creature.riseAge += a_frameTime;
				a_look.isPool = true;
				a_look.poolCenter = ToPoint(a_creature.risePlace);
				a_look.poolSize = Envelope(a_creature.riseAge, 1.0f, 0.6f, kRiseTime);
				return;
			}
			if (a_creature.riseAge < kRiseTime + kGrowTime) {
				a_creature.riseAge += a_frameTime;
				a_look.sizeScale = std::max(Ramp(kRiseTime, kRiseTime + kGrowTime, a_creature.riseAge), 0.05f);
			}
			if (a_creature.passage >= 0.0f) {
				UpdatePassage(a_husk, a_creature, a_frameTime);
				if (a_creature.passage >= 0.0f) {
					a_look.isPool = true;
					a_look.poolCenter = ToPoint(a_creature.passagePlace);
					a_look.poolSize = Ramp(0.0f, 0.25f, a_creature.passage);
				}
				return;
			}
			a_creature.bladeHit = std::max(a_creature.bladeHit - a_frameTime, 0.0f);
			DrawBlade(a_husk, a_creature, a_frame);
			const auto* attack = GetLandedAttack(a_husk, a_creature.attackState);
			if (a_husk.IsInKillMove())
				return;
			if (a_creature.tier == Tier::kSpectre || a_creature.tier == Tier::kKing) {
				UpdateBreath(a_husk, a_creature, a_frameTime, a_look);
				if (a_creature.inhale > kExhaleLimit && !a_creature.exhaled)
					Exhale(a_husk, a_creature);
			}
			if (attack && IsHeavy(*attack))
				SendSerpent(a_husk, a_creature);
			if (a_creature.tier == Tier::kKing && a_creature.inCombat && a_creature.burning <= 0.0f && !IsRaised(a_husk) && GetTarget(a_husk)) {
				if (const auto due = GetDuePassage(GetHealthShare(a_husk), GetNumber(a_husk, kBits)))
					StartPassage(a_husk, a_creature, due);
			}
		}

		/** @brief Cast Out. Hovering and with a spell always ready, the AI never comes to it by itself. */
		void UpdatePush(RE::Actor& a_maiden, Creature& a_creature, RE::Actor* a_target, const RE::BSFixedString& a_push, float a_frameTime)
		{
			const auto isClose = [&] {
				const auto way = a_target->GetPosition() - a_maiden.GetPosition();
				return std::hypot(way.x, way.y) < kPushRange && std::abs(way.z) < kPushHeight;
			};
			const bool isFree = a_target && a_creature.inCombat && a_creature.casting.special == Special::kNone && !a_maiden.IsStaggering() && !a_maiden.IsInKillMove();
			if (a_creature.pushAge >= 0.0f) {
				a_creature.pushAge += a_frameTime;
				if (a_creature.pushAge < kPushDelay)
					return;
				const bool isPossible = isFree && isClose();
				if (isPossible) {
					const auto way = a_target->GetPosition() - a_maiden.GetPosition();
					a_maiden.SetHeading(std::atan2(way.x, way.y));
					if (StartAttack(a_maiden, a_push)) {
						a_creature.pushAge = -1.0f;
						return;
					}
				}
				if (isPossible && a_creature.pushAge < kPushPatience)
					return;
				// Every attempt costs her a spell, so not at once again.
				Note("{} does not get to push, {}", Describe(&a_maiden), isPossible ? "her graph refuses" : "he is gone");
				a_creature.pushAge = -1.0f;
				a_creature.nextPush = Now() + kPushRetry;
				return;
			}
			if (!isFree || Now() < a_creature.nextPush || a_maiden.IsAttacking() || !a_maiden.AsActorState()->IsWeaponDrawn() || !isClose() ||
				staggers.GetRemaining(a_target->GetFormID(), Now(), kStaggerInterval) > 0.0f)
				return;
			a_maiden.InterruptCast(false);
			a_maiden.NotifyAnimationGraph("Spell_Interrupt");
			a_creature.nextPush = Now() + kPushInterval;
			a_creature.pushAge = 0.0f;
		}

		void UpdateMaiden(RE::Actor& a_maiden, Creature& a_creature, float a_frameTime, Visuals::ActorLook& a_look)
		{
			static const RE::BSFixedString push = "attackStart_TouchPush";
			const auto                     target = GetTarget(a_maiden);
			auto*                          process = GetHighProcess(a_maiden);
			const bool                     pushing = process && process->attackData && process->attackData->event == push;
			const bool                     landed = GetLandedAttack(a_maiden, a_creature.attackState) != nullptr;
			if (pushing && landed)
				StartRing(a_maiden);
			else if (pushing && target && a_creature.attackState != 0 && a_creature.attackState < 3 && staggers.GetRemaining(target->GetFormID(), Now(), kStaggerInterval) > 0.0f)
				a_maiden.NotifyAnimationGraph("attackStop");  // Somebody has just staggered him

			UpdatePush(a_maiden, a_creature, target.get(), push, a_frameTime);
			auto& casting = a_creature.casting;
			if (casting.special != Special::kNone) {
				UpdateCasting(a_maiden, a_creature, a_frameTime);
			} else if (a_creature.inCombat && target && a_creature.pushAge < 0.0f && !(pushing && a_creature.attackState != 0) && !a_maiden.IsInKillMove()) {
				const auto       mote = FindMote(a_maiden);
				const MaidenPlan::View view{ GetHealthShare(a_maiden), (GetNumber(a_maiden, kBits) & kSunUsed) != 0,
					target->GetPosition().GetDistance(a_maiden.GetPosition()) < kEclipseRange, mote != nullptr };
				const auto       special = a_creature.plan.Choose(Now(), view);
				if (auto* spell = GetSpell(special)) {
					casting.special = special;
					Note("{} is offered special {} at {:.0f}% health", Describe(&a_maiden), static_cast<int>(special), view.healthShare * 100.0f);
					if (special == Special::kDevour)
						casting.mote = mote->GetHandle();
					a_maiden.AddSpell(spell);
				}
			}

			const float windup = casting.special == Special::kEclipse && casting.recovery < 0.0f && casting.windup >= 0.0f ? kEclipseGathered * Ramp(0.0f, kWindup, casting.windup) : 0.0f;
			const float eclipse = std::max(windup, GetEclipse(a_maiden.GetFormID()));
			a_look.reachScale = std::lerp(1.0f, 2.5f, eclipse);  // From 600 to 1500, and from 2 to 6
			a_look.strengthScale = std::lerp(1.0f, 3.0f, eclipse);
		}

		/** @brief The vanilla wispmother's five glowing veils: no texture set of ours reaches their effect shaders. Every time, since the model may be loaded anew. */
		void HideVeils(RE::Actor& a_maiden)
		{
			static const std::array<RE::BSFixedString, 5> veils{ "ArmMagic01", "ArmMagic02", "SideViewMagic", "FrontVeiwMagic", "SkirtMagic" };
			auto* body = a_maiden.Get3D(false);
			if (!body)
				return;
			for (const auto& name : veils) {
				if (auto* veil = body->GetObjectByName(name); veil && !veil->GetAppCulled())
					veil->SetAppCulled(true);
			}
		}

		void UpdateMote(RE::Actor& a_mote, Visuals::ActorLook& a_look)
		{
			const auto feedings = GetNumber(a_mote, kFeedings);
			a_look.feedings = std::min(feedings, kMaxFeedings);
			a_look.sizeScale = 1.0f + 0.25f * static_cast<float>(a_look.feedings);
			for (const auto& [id, creature] : creatures) {
				const auto& casting = creature.casting;
				if (casting.special != Special::kDevour || casting.windup < 0.0f || casting.recovery >= 0.0f || casting.mote.get().get() != &a_mote)
					continue;
				if (auto* maiden = RE::TESForm::LookupByID<RE::Actor>(id); maiden && maiden->Is3DLoaded()) {
					a_look.hasTether = true;
					a_look.tetherEnd = ToPoint(GetCenter(*maiden));
				}
			}
		}

		/** @brief The first look at a creature since a load, or since it was last near: brings what lasts and what does not together again. */
		void Meet(RE::Actor& a_actor, Creature& a_creature)
		{
			a_creature.kind = Forms::GetKind(a_actor);
			a_creature.tier = Forms::GetTier(a_actor);
			if (a_actor.IsDead()) {
				Die(a_actor, a_creature, false);
				return;
			}
			const auto bits = GetNumber(a_actor, kBits);
			if ((bits & kDeathHandled) && !IsRaised(a_actor))
				StartOver(a_actor);
			else
				DigOut(a_actor);
			if (GetAmbush(a_actor) && GetValue(a_actor, kAwake) < 0.5f) {
				a_creature.asleep = true;
				SetValue(a_actor, RE::ActorValue::kAggression, 0.0f);
			}
			if (a_creature.kind == Kind::kMaiden) {
				for (const auto special : { Special::kEclipse, Special::kFallenSun, Special::kDevour }) {
					if (auto* spell = GetSpell(special); spell && a_actor.HasSpell(spell))
						a_actor.RemoveSpell(spell);
				}
				if (a_actor.IsInCombat()) {
					const auto target = GetTarget(a_actor);
					a_creature.inCombat = true;
					a_creature.plan.EnterCombat(Now(), target && HasLight(*target), GetNumber(a_actor, kDevours));
				}
			}
		}

		void UpdateCreature(RE::Actor& a_actor, float a_frameTime, Visuals::Frame& a_frame)
		{
			const auto id = a_actor.GetFormID();
			auto [entry, isNew] = creatures.try_emplace(id);
			auto& creature = entry->second;
			if (isNew)
				Meet(a_actor, creature);
			creature.seen = Now();
			if (creature.kind == Kind::kMaiden)
				HideVeils(a_actor);

			Visuals::ActorLook look;
			look.actor = id;
			if (a_actor.IsDead()) {
				if (!creature.dead)
					Die(a_actor, creature, true);
				UpdateDead(a_actor, creature, a_frameTime, look);
				a_frame.looks.push_back(look);
				return;
			}
			if (creature.dead) {
				// Raised, or alive again after a reset.
				creature = {};
				Meet(a_actor, creature);
				creature.seen = Now();
			}

			const bool inCombat = a_actor.IsInCombat();
			if (inCombat && !creature.inCombat && creature.kind == Kind::kMaiden) {
				const auto target = GetTarget(a_actor);
				creature.plan.EnterCombat(Now(), target && HasLight(*target));
				SetValue(a_actor, kDevours, 0.0f);
			}
			creature.inCombat = inCombat;
			creature.burning = std::max(creature.burning - a_frameTime, 0.0f);
			look.burnt = GetBurnt(creature.burning);

			switch (creature.kind) {
			case Kind::kHusk:
				UpdateHusk(a_actor, creature, a_frameTime, look, a_frame);
				break;
			case Kind::kMaiden:
				UpdateMaiden(a_actor, creature, a_frameTime, look);
				break;
			case Kind::kMote:
				UpdateMote(a_actor, look);
				break;
			default:
				break;
			}
			a_frame.looks.push_back(look);
		}

		/** @brief Notes when anybody our creatures fight begins to stagger, whoever caused it. */
		void WatchStaggers(const std::vector<RE::NiPointer<RE::Actor>>& a_creatures)
		{
			std::unordered_map<RE::FormID, bool> current;
			for (const auto& creature : a_creatures) {
				const auto target = GetTarget(*creature);
				if (!target || current.contains(target->GetFormID()))
					continue;
				const auto id = target->GetFormID();
				const bool isStaggering = target->IsStaggering();
				const auto before = staggering.find(id);
				if (isStaggering && (before == staggering.end() || !before->second))
					staggers.Start(id, Now());
				current[id] = isStaggering;
			}
			staggering = std::move(current);
			staggers.Prune(Now(), kStaggerInterval);
			spellHits.Prune(Now(), 0.5f);
			sunHits.Prune(Now(), kSunHitInterval);
		}

		/** @brief The Rebuffed Wedding Band: the wearer's heavy attacks send a serpent too. */
		void UpdateRing(RE::PlayerCharacter& a_player)
		{
			const auto* attack = GetLandedAttack(a_player, playerAttackState);
			if (!attack || !IsHeavy(*attack) || Now() - lastRingSerpent < kRingSerpentInterval || a_player.IsInKillMove() || !WearsWeddingBand(a_player))
				return;
			auto* spell = Forms::Get<RE::SpellItem>(FormIDs::SP_Serpent_Ring);
			if (!spell)
				return;
			lastRingSerpent = Now();
			const auto direction = GetForward(a_player);
			StartSerpent(a_player, a_player.GetPosition() + direction * 40.0f, direction, *spell);
		}

		float GetNightShare(Tier a_tier)
		{
			switch (a_tier) {
			case Tier::kHusk:
				return 0.8f;
			case Tier::kShadow:
				return 0.9f;
			default:
				return 1.0f;
			}
		}

		/** @brief While Husks fight the player or his friends, day turns into night. */
		void UpdateNight(RE::PlayerCharacter& a_player, const std::vector<RE::NiPointer<RE::Actor>>& a_creatures, float a_frameTime, Visuals::Frame& a_frame)
		{
			float         share = 0.0f;
			std::uint32_t count = 0;
			for (const auto& actor : a_creatures) {
				const auto entry = creatures.find(actor->GetFormID());
				if (entry == creatures.end() || entry->second.kind != Kind::kHusk || entry->second.dead || entry->second.asleep || !entry->second.inCombat)
					continue;
				const auto target = GetTarget(*actor);
				if (!target || !(target->IsPlayerRef() || target->IsPlayerTeammate() || target->GetCommandingActor().get() == std::addressof(a_player)))
					continue;
				const float closeness = 1.0f - Ramp(kNightRange, kNightEnd, actor->GetPosition().GetDistance(a_player.GetPosition()));
				if (closeness <= 0.0f)
					continue;
				share = std::max(share, GetNightShare(entry->second.tier) * closeness);
				++count;
			}
			dawn = std::max(dawn - a_frameTime, 0.0f);
			const float before = std::exchange(night, MoveNight(night, GetNight(share, count), a_frameTime, dawn > 0.0f));
			if ((before > 0.0f) != (night > 0.0f))
				Note("{}", night > 0.0f ? "Night falls" : "The night is over");
			a_frame.night = night;
			if (night <= 0.0f)
				return;
			const auto* cell = a_player.GetParentCell();
			const auto* calendar = RE::Calendar::GetSingleton();
			a_frame.isInside = cell && cell->IsInteriorCell();
			a_frame.daylight = calendar ? GetDaylight(calendar->GetHour()) : 1.0f;
			a_frame.hasLight = HasLight(a_player);
		}

		// Events, on the main thread

		void OnDive(RE::Actor& a_mote, RE::Actor& a_target)
		{
			const auto feedings = GetNumber(a_mote, kFeedings);
			const bool isElder = Forms::GetTier(a_mote) == Tier::kElderMote;
			const bool ateLight = HasLight(a_target);
			if (auto* spell = Forms::Get<RE::SpellItem>(isElder ? FormIDs::SP_EmberDrain_Elder : FormIDs::SP_EmberDrain))
				Hit(&a_mote, a_target, *spell, (isElder ? 12.0f : 6.0f) * GetDiveScale(feedings));
			Note("Dive of {}: fed {} times before{}", Describe(&a_mote), feedings, ateLight ? ", eats the light" : "");
			if (ateLight)
				PutOutLight(a_target);
			ApplyGloom(a_mote, a_target);
			SetValue(a_mote, kFeedings, static_cast<float>(Feed(feedings, ateLight)));
		}

		/** @brief Sunlight, the one thing they fear: it hurts them more, takes their darkness and tears the night open. */
		/** @brief Makes a_cause the target, also in the game's own selector, which would take its old one back at once. */
		void TurnOn(RE::Actor& a_maiden, RE::Actor& a_cause)
		{
			const auto handle = a_cause.GetHandle();
			auto*      combat = a_maiden.GetActorRuntimeData().combatController;
			if (!combat || combat->targetHandle == handle)
				return;
			a_maiden.StartCombat(&a_cause);  // Makes the target known to her group
			combat = a_maiden.GetActorRuntimeData().combatController;
			if (!combat)
				return;
			auto* selector = combat->GetRuntimeData().currentTargetSelector;
			static const REL::Relocation<std::uintptr_t> standard{ RE::VTABLE_CombatTargetSelectorStandard[0] };
			if (selector && *reinterpret_cast<const std::uintptr_t*>(selector) == standard.address()) {
				selector->targetHandle = handle;
				selector->unk28.timer += kBurnTime;  // Until its next choice
			}
			combat->targetHandle = handle;
			a_maiden.GetActorRuntimeData().currentCombatTarget = handle;
			Note("{} turns on {}", Describe(&a_maiden), Describe(&a_cause));
		}

		void OnSunlight(RE::Actor& a_target, RE::Actor& a_cause, float a_damage)
		{
			const auto entry = creatures.find(a_target.GetFormID());
			if (entry == creatures.end() || entry->second.dead || Forms::GetKind(a_cause) != Kind::kNone)
				return;
			if (a_target.IsDead()) {
				// This was the killing blow; its death is the next event.
				Note("Sunlight of {} kills {}", Describe(&a_cause), Describe(&a_target));
				entry->second.burning = kBurnTime;
				dawn = kDawnTime;
				return;
			}
			if (!sunHits.Try(a_target.GetFormID(), Now(), kSunHitInterval))
				return;
			auto&       creature = entry->second;
			const float bonus = GetSunBonus(a_damage);
			Note("Sunlight of {} burns {}: {:.0f} more", Describe(&a_cause), Describe(&a_target), bonus);
			// First, for a death by the blow itself.
			creature.burning = kBurnTime;
			dawn = kDawnTime;
			if (creature.kind == Kind::kMaiden) {
				EndEclipse(a_target.GetFormID());
				if (creature.casting.special != Special::kNone && creature.casting.recovery < 0.0f)
					Interrupt(a_target, creature);
				// Whoever wields it is the real threat to her.
				if (IsEnemy(a_target, a_cause) && CanBeHit(a_cause))
					TurnOn(a_target, a_cause);
			}
			if (auto* burn = Forms::Get<RE::SpellItem>(FormIDs::SP_Sunburn))
				Hit(&a_cause, a_target, *burn, bonus);
		}

		void OnHit(const Event& a_event)
		{
			auto* target = RE::TESForm::LookupByID<RE::Actor>(a_event.actor);
			if (Settings::IsDiagnosing())
				Note("  hit event: {} by {} with {}{}", Describe(target), Describe(RE::TESForm::LookupByID(a_event.cause)), Describe(RE::TESForm::LookupByID(a_event.source)), a_event.blocked ? ", blocked" : "");
			auto* cause = RE::TESForm::LookupByID<RE::Actor>(a_event.cause);
			if (!target || !cause || target == cause)
				return;
			if (const auto sleeper = creatures.find(a_event.actor); sleeper != creatures.end() && sleeper->second.asleep && !target->IsDead()) {
				if (const auto* furniture = GetAmbush(*target))
					sleeper->second.risePlace = furniture->GetPosition();
				Wake(*target, sleeper->second);
			}

			const auto* source = a_event.source ? RE::TESForm::LookupByID(a_event.source) : nullptr;
			if (Forms::GetKind(*target) != Kind::kNone && !IsAnyOf(a_event.source, { FormIDs::SP_Sunburn })) {
				if (const float damage = Sunlight::GetDamage(source, cause, target); damage > 0.0f)
					OnSunlight(*target, *cause, damage);
			}
			if (source && source->As<RE::MagicItem>()) {
				// The game reports a lance or a breath twice at the same moment.
				if (!spellHits.Try(a_event.actor ^ std::rotl(a_event.cause, 8) ^ std::rotl(a_event.source, 16), Now(), 0.5f))
					return;
				const bool isBreath = IsBreath(a_event.source);
				if (isBreath || IsAnyOf(a_event.source, { FormIDs::SP_BlackLance, FormIDs::SP_BlackLance_Queen, FormIDs::SP_BlackLance_Player }))
					ApplyGloom(*cause, *target);
				// In a spell of its own, or the Gloom bonus of the breath's damage would strengthen it too.
				if (auto* stagger = isBreath ? Forms::Get<RE::SpellItem>(FormIDs::SP_Stagger) : nullptr)
					Hit(cause, *target, *stagger);
				return;
			}
			if (a_event.blocked)
				return;
			switch (Forms::GetKind(*cause)) {
			case Kind::kHusk:
				ApplyGloom(*cause, *target);
				if (const auto husk = creatures.find(a_event.cause); husk != creatures.end())
					husk->second.bladeHit = 1.0f;
				break;
			case Kind::kMote:
				if (!cause->IsDead() && CanBeHit(*target))
					OnDive(*cause, *target);
				break;
			case Kind::kNone:
				if (cause->IsPlayerRef() && WearsWeddingBand(*cause))
					ApplyGloom(*cause, *target);
				break;
			default:
				break;
			}
		}

		void OnCast(const Event& a_event)
		{
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_event.actor);
			const auto entry = creatures.find(a_event.actor);
			if (!caster || entry == creatures.end() || caster->IsDead())
				return;
			if (entry->second.kind == Kind::kMaiden)
				OnMaidenCast(*caster, entry->second, a_event.source);
			else if (entry->second.kind == Kind::kHusk && IsBreath(a_event.source))
				Exhale(*caster, entry->second);
		}

		void HandleEvents()
		{
			std::vector<Event> events;
			{
				const std::scoped_lock lock(eventLock);
				events.swap(pendingEvents);
			}
			for (const auto& event : events) {
				if (event.type == Event::Type::kHit) {
					OnHit(event);
					continue;
				}
				if (event.type == Event::Type::kCast) {
					OnCast(event);
					continue;
				}
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(event.actor);
				if (!actor || Forms::GetKind(*actor) == Kind::kNone)
					continue;
				if (event.type == Event::Type::kReset) {
					creatures.erase(event.actor);
					if (!actor->IsDead())
						StartOver(*actor);
				} else if (actor->IsDead()) {
					// Also for one that dies out of the player's sight.
					auto [entry, isNew] = creatures.try_emplace(event.actor);
					auto& creature = entry->second;
					creature.kind = Forms::GetKind(*actor);
					creature.tier = Forms::GetTier(*actor);
					creature.seen = Now();
					if (!creature.dead)
						Die(*actor, creature, actor->Is3DLoaded());
				}
			}
		}

		void Update(RE::PlayerCharacter& a_player, float a_frameTime)
		{
			Visuals::Frame frame;
			if (Settings::IsDiagnosing()) {
				static float         known = 0.0f;
				static std::uint32_t frames = 0;
				if (++frames % 60 == 0)
					Settings::LoadChanges();
				const float  health = GetValue(a_player, RE::ActorValue::kHealth);
				if (known - health > 0.5f)
					Note("  the player loses {:.1f} health", known - health);
				known = health;
			}
			HandleEvents();

			std::vector<RE::NiPointer<RE::Actor>> ours;
			ForEachActor([&](RE::Actor& a_actor) {
				if (!a_actor.IsDisabled() && Forms::GetKind(a_actor) != Kind::kNone)
					ours.emplace_back(&a_actor);
			});
			WatchStaggers(ours);
			for (const auto& actor : ours)
				UpdateCreature(*actor, a_frameTime, frame);
			std::erase_if(creatures, [](const auto& a_entry) { return Now() - a_entry.second.seen > kForgetTime; });

			UpdateNight(a_player, ours, a_frameTime, frame);
			UpdateRing(a_player);
			Attacks::Update(a_frameTime, frame);
			Items::Update(a_frameTime, frame);
			Visuals::Publish(std::move(frame));
		}

		/** @brief The player's own update: once a frame on the main thread, with the game's time, and not at all while a menu pauses the game. */
		struct PlayerUpdate
		{
			static void thunk(RE::PlayerCharacter* a_player, float a_delta)
			{
				func(a_player, a_delta);
				auto* ui = RE::UI::GetSingleton();
				if (a_player && a_player->Is3DLoaded() && a_delta > 0.0f && !(ui && ui->GameIsPaused()))
					Update(*a_player, std::min(a_delta, 0.25f));
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};
	}

	void Install()
	{
		static bool installed = false;
		if (std::exchange(installed, true))
			return;
		if (auto* data = RE::TESDataHandler::GetSingleton())
			ambushFurniture = data->LookupForm(0x00825D, "Dawnguard.esm");  // DLC1GroundAmbush01
		static Sinks sinks;
		if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
			holder->AddEventSink<RE::TESHitEvent>(&sinks);
			holder->AddEventSink<RE::TESSpellCastEvent>(&sinks);
			holder->AddEventSink<RE::TESDeathEvent>(&sinks);
			holder->AddEventSink<RE::TESResetEvent>(&sinks);
		}
		REL::Relocation<std::uintptr_t> table{ RE::VTABLE_PlayerCharacter[0] };
		PlayerUpdate::func = table.write_vfunc(REL::Relocate(0xAD, 0xAD, 0xAF), PlayerUpdate::thunk);
	}

	bool IsBurning(const RE::Actor& a_actor)
	{
		const auto entry = creatures.find(a_actor.GetFormID());
		return entry != creatures.end() && entry->second.burning > 0.0f;
	}

	void Reset()
	{
		{
			const std::scoped_lock lock(eventLock);
			pendingEvents.clear();
		}
		creatures.clear();
		staggering.clear();
		staggers.Clear();
		spellHits.Clear();
		playerAttackState = 0;
		lastRingSerpent = -kLongDead;
		night = 0.0f;
		dawn = 0.0f;
		sunHits.Clear();
		Attacks::Reset();
		Visuals::Clear();
	}
}
