#include "Attacks.h"
#include "Creatures.h"
#include "FormIDs.h"
#include "Gameplay.h"
#include "Shapes.h"

#include <chrono>
#include <random>

namespace Terrors::Items
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using Visuals::Point;

		constexpr float kCheckInterval = 0.25f;
		constexpr float kRescueInterval = 2.0f;
		constexpr auto  kSwapTime = 150ms;           // The game takes one ring off in the moment it puts another on
		constexpr float kRingChance = 0.15f;
		constexpr float kEmberDelay = 1.0f;          // After the Collapse
		constexpr float kVanishDelay = 3.0f;
		constexpr float kVeilHealth = 0.3f;
		constexpr float kVeilInterval = 120.0f;
		constexpr float kSunRange = 3000.0f;
		constexpr float kSunDamage = 80.0f;          // As a Maiden's
		constexpr float kSunAim = 0.94f;             // Cosine of 20 degrees
		constexpr std::uint32_t kPoisonHits = 3;
		constexpr std::uint32_t kLivingFeedings = 3;

		constexpr auto kFeedings = RE::ActorValue::kVariable05;
		constexpr auto kBits = RE::ActorValue::kVariable06;
		constexpr auto kGoneSince = RE::ActorValue::kVariable08;  // On a dead Mote: the game day it was taken away, or 0

		/** @brief What the global of a ring holds. 1 to 5: the ring dropped, and this one of the five placed Kings or Queens still has it. */
		constexpr int kNotDropped = 0;
		constexpr int kDelivered = -1;

		struct RingDrop
		{
			Tier                      tier;
			RE::FormID                ring;
			RE::FormID                global;
			std::array<RE::FormID, 5> placed;
		};

		constexpr std::array kDrops{
			RingDrop{ Tier::kQueen, FormIDs::RG_Chastity, FormIDs::GL_ChastityDropped,
				{ FormIDs::REF_Queen1, FormIDs::REF_Queen2, FormIDs::REF_Queen3, FormIDs::REF_Queen4, FormIDs::REF_Queen5 } },
			RingDrop{ Tier::kKing, FormIDs::RG_Wedding, FormIDs::GL_WeddingDropped,
				{ FormIDs::REF_King1, FormIDs::REF_King2, FormIDs::REF_King3, FormIDs::REF_King4, FormIDs::REF_King5 } },
		};

		// Events

		struct Event
		{
			enum class Type : std::uint8_t
			{
				kEquip,
				kCast,
				kPoisonUsed,
				kRingMoved,
				kVeilMoved,
				kHit,
				kCell
			};

			Type              type = Type::kEquip;
			RE::FormID        form = 0;
			RE::FormID        from = 0;
			RE::FormID        to = 0;
			bool              equipped = false;
			Clock::time_point time = Clock::now();
		};

		std::mutex         eventLock;
		std::vector<Event> pendingEvents;

		/** @brief Events come from any thread: they are only written down here. */
		void Queue(const Event& a_event)
		{
			constexpr std::size_t kMaxEvents = 256;
			const std::scoped_lock lock(eventLock);
			if (pendingEvents.size() < kMaxEvents)
				pendingEvents.push_back(a_event);
		}

		// The records, found once. Any of them may be missing.
		struct Records
		{
			RE::TESObjectARMO*  chastity = nullptr;
			RE::TESObjectARMO*  wedding = nullptr;
			RE::TESObjectARMO*  veil = nullptr;
			RE::TESObjectLIGH*  lantern = nullptr;
			RE::AlchemyItem*    rime = nullptr;
			RE::AlchemyItem*    venom = nullptr;
			RE::SpellItem*      nightSight = nullptr;
			RE::SpellItem*      ringSmoke = nullptr;
			RE::SpellItem*      lanternAbility = nullptr;
			RE::FormID          graspingDark = 0;
			RE::FormID          eclipse = 0;
			RE::FormID          staffEnchantment = 0;
		} records;

		RE::FormID GetID(const RE::TESForm* a_form)
		{
			return a_form ? a_form->GetFormID() : 0;
		}

		bool IsRing(RE::FormID a_form)
		{
			return a_form && (a_form == GetID(records.chastity) || a_form == GetID(records.wedding));
		}

		bool IsOurPoison(RE::FormID a_form)
		{
			return a_form && (a_form == GetID(records.rime) || a_form == GetID(records.venom));
		}

		class Sinks :
			public RE::BSTEventSink<RE::TESEquipEvent>,
			public RE::BSTEventSink<RE::TESSpellCastEvent>,
			public RE::BSTEventSink<RE::TESContainerChangedEvent>,
			public RE::BSTEventSink<RE::TESHitEvent>,
			public RE::BSTEventSink<RE::TESCellFullyLoadedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				if (a_event && IsRing(a_event->baseObject) && a_event->actor && a_event->actor->IsPlayerRef())
					Queue({ .type = Event::Type::kEquip, .form = a_event->baseObject, .equipped = a_event->equipped });
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
			{
				if (a_event && a_event->spell && a_event->object && a_event->object->IsPlayerRef() &&
					(a_event->spell == records.graspingDark || a_event->spell == records.eclipse || a_event->spell == records.staffEnchantment))
					Queue({ .type = Event::Type::kCast, .form = a_event->spell });
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (!a_event)
					return RE::BSEventNotifyControl::kContinue;
				// A poison that leaves the player for nowhere, not even the floor, went onto a weapon.
				if (IsOurPoison(a_event->baseObj) && a_event->oldContainer == kPlayer && !a_event->newContainer && !a_event->reference)
					Queue({ .type = Event::Type::kPoisonUsed, .form = a_event->baseObj });
				else if (IsRing(a_event->baseObj))
					Queue({ .type = Event::Type::kRingMoved, .form = a_event->baseObj, .from = a_event->oldContainer, .to = a_event->newContainer });
				else if (records.veil && a_event->baseObj == records.veil->GetFormID())
					Queue({ .type = Event::Type::kVeilMoved, .form = a_event->baseObj, .to = a_event->newContainer });
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (a_event && a_event->cause && a_event->cause->IsPlayerRef() && !a_event->flags.any(RE::TESHitEvent::Flag::kHitBlocked))
					Queue({ .type = Event::Type::kHit, .form = a_event->source });
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESCellFullyLoadedEvent* a_event, RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override
			{
				if (a_event && a_event->cell)
					Queue({ .type = Event::Type::kCell, .form = a_event->cell->GetFormID() });
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			static constexpr RE::FormID kPlayer = 0x14;
		};

		// What is known since the last load

		struct DeadMote
		{
			RE::ActorHandle mote;
			float           age = 0.0f;
		};

		struct Coating
		{
			const RE::AlchemyItem* poison = nullptr;
			std::uint32_t          hits = 0;
			float                  smoke = 0.0f;  // 1 to 0 after a hit
		};

		std::vector<DeadMote>   deadMotes;
		std::array<Coating, 2>  coatings;  // Right hand, left hand
		std::vector<RE::FormID> usedPoisons;
		bool                    wearsRing = false;
		bool                    refusing = false;
		RE::FormID              newestRing = 0;
		RE::FormID              removedRing = 0;
		Clock::time_point       newestTime{};
		Clock::time_point       removedTime{};
		float                   checkTimer = 0.0f;
		float                   rescueTimer = 0.0f;
		float                   veilTimer = 0.0f;
		float                   smokeTime = 0.0f;

		Point ToPoint(const RE::NiPoint3& a_point)
		{
			return { a_point.x, a_point.y, a_point.z };
		}

		float GetValue(const RE::Actor& a_actor, RE::ActorValue a_value)
		{
			const auto* owner = a_actor.AsActorValueOwner();
			return owner ? owner->GetActorValue(a_value) : 0.0f;
		}

		void SetValue(RE::Actor& a_actor, RE::ActorValue a_value, float a_number)
		{
			if (auto* owner = a_actor.AsActorValueOwner())
				owner->SetActorValue(a_value, a_number);
		}

		std::uint32_t GetNumber(const RE::Actor& a_actor, RE::ActorValue a_value)
		{
			return static_cast<std::uint32_t>(std::max(GetValue(a_actor, a_value), 0.0f) + 0.5f);
		}

		bool HasBits(const RE::Actor& a_actor, std::uint32_t a_bits)
		{
			return (GetNumber(a_actor, kBits) & a_bits) != 0;
		}

		RE::InventoryEntryData* FindEntry(RE::TESObjectREFR& a_ref, const RE::TESBoundObject* a_object)
		{
			const auto* changes = a_object ? a_ref.GetInventoryChanges(true) : nullptr;
			if (!changes || !changes->entryList)
				return nullptr;
			for (auto* entry : *changes->entryList) {
				if (entry && entry->object == a_object)
					return entry;
			}
			return nullptr;
		}

		/** @brief On either hand: mods let rings be worn on the left one. */
		RE::ExtraDataList* FindWorn(RE::TESObjectREFR& a_ref, const RE::TESBoundObject* a_object)
		{
			const auto* entry = FindEntry(a_ref, a_object);
			if (!entry || !entry->extraLists)
				return nullptr;
			for (auto* list : *entry->extraLists) {
				if (list && (list->HasType<RE::ExtraWorn>() || list->HasType<RE::ExtraWornLeft>()))
					return list;
			}
			return nullptr;
		}

		bool Has(RE::TESObjectREFR& a_ref, const RE::TESBoundObject* a_object)
		{
			const auto* entry = FindEntry(a_ref, a_object);
			return entry && entry->countDelta > 0;
		}

		/** @brief Abilities are kept in the save, so what the player has is compared with what he should have, not with what was given. */
		void SetAbility(RE::Actor& a_actor, RE::SpellItem* a_ability, bool a_wanted)
		{
			if (!a_ability || a_actor.HasSpell(a_ability) == a_wanted)
				return;
			if (a_wanted)
				a_actor.AddSpell(a_ability);
			else
				a_actor.RemoveSpell(a_ability);
		}

		// The rings on the hand

		void SayRefusal()
		{
			auto* message = Forms::Get<RE::BGSMessage>(FormIDs::MS_RingsRefuse);
			if (!message)
				return;
			RE::BSString text;
			message->GetDescription(text, message);
			if (!text.empty())
				RE::SendHUDMessage::ShowHUDMessage(text.c_str());
		}

		void OnRingEquipped(const Event& a_event)
		{
			if (a_event.equipped) {
				newestRing = a_event.form;
				newestTime = a_event.time;
			} else {
				removedRing = a_event.form;
				removedTime = a_event.time;
			}
			checkTimer = 0.0f;
			// The usual case: there is one place for a ring, and the game itself took the other one off for the new one.
			const auto apart = newestTime > removedTime ? newestTime - removedTime : removedTime - newestTime;
			if (newestRing && removedRing && newestRing != removedRing && apart < kSwapTime && !refusing) {
				removedRing = 0;
				SayRefusal();
			}
		}

		void UpdateRings(RE::PlayerCharacter& a_player)
		{
			auto* const chastity = FindWorn(a_player, records.chastity);
			auto* const wedding = FindWorn(a_player, records.wedding);
			wearsRing = chastity || wedding;
			if (chastity && wedding) {
				if (!std::exchange(refusing, true))
					SayRefusal();
				const bool keepsChastity = newestRing == GetID(records.chastity);
				if (auto* equipment = RE::ActorEquipManager::GetSingleton())
					equipment->UnequipObject(&a_player, keepsChastity ? records.wedding : records.chastity, keepsChastity ? wedding : chastity);
			} else {
				refusing = false;
			}
			SetAbility(a_player, records.nightSight, wearsRing);
			SetAbility(a_player, records.ringSmoke, wearsRing && !Creatures::IsDrawing());
		}

		// How the rings come into the world

		float Roll()
		{
			static std::mt19937 generator{ std::random_device{}() };
			return std::uniform_real_distribution<float>(0.0f, 1.0f)(generator);
		}

		/** @brief Still to be killed. A placed one that another mod removed, switched off or deleted never comes back into the count. */
		bool IsLeft(RE::FormID a_localID)
		{
			const auto* actor = Forms::Get<RE::Actor>(a_localID);
			return actor && !actor->IsDeleted() && !actor->IsMarkedForDeletion() && !actor->IsDisabled() && !actor->IsDead() && !HasBits(*actor, Rules::kDeathHandled);
		}

		int GetState(const RingDrop& a_drop)
		{
			const auto* global = Forms::Get<RE::TESGlobal>(a_drop.global);
			return global ? static_cast<int>(std::lround(global->value)) : kDelivered;
		}

		void SetState(const RingDrop& a_drop, int a_state)
		{
			if (auto* global = Forms::Get<RE::TESGlobal>(a_drop.global))
				global->value = static_cast<float>(a_state);
		}

		void RollForRing(RE::Actor& a_actor, Tier a_tier)
		{
			const auto drop = std::ranges::find(kDrops, a_tier, &RingDrop::tier);
			if (drop == kDrops.end() || GetState(*drop) != kNotDropped)
				return;
			const auto place = std::ranges::find_if(drop->placed, [&](RE::FormID a_localID) { return Forms::Get(a_localID) == &a_actor; });
			if (place == drop->placed.end())
				return;  // Summoned, or put there with the console
			const bool isLast = std::ranges::none_of(drop->placed, [&](RE::FormID a_localID) { return a_localID != *place && IsLeft(a_localID); });
			const float roll = Roll();
			Attacks::Note("Ring roll for {}: {:.2f}{}", Attacks::Describe(&a_actor), roll, isLast ? ", the last one" : "");
			if (!isLast && roll >= kRingChance)
				return;
			auto* ring = Forms::Get<RE::TESObjectARMO>(drop->ring);
			if (!ring)
				return;
			a_actor.AddObjectToContainer(ring, nullptr, 1, nullptr);
			SetState(*drop, static_cast<int>(place - drop->placed.begin()) + 1);
		}

		void OnRingMoved(const Event& a_event)
		{
			if (!a_event.to)
				return;  // Lost with a body that was cleaned up, perhaps: see RescueRing
			for (const auto& drop : kDrops) {
				const int state = GetState(drop);
				if (state < 1 || state > static_cast<int>(drop.placed.size()) || GetID(Forms::Get(drop.ring)) != a_event.form)
					continue;
				const auto holder = GetID(Forms::Get(drop.placed[state - 1]));
				if (a_event.to != holder && (a_event.from == holder || a_event.to == 0x14))
					SetState(drop, kDelivered);
			}
		}

		/** @brief Outdoors a body that was cleaned up may count as part of the whole land, not of the cell it lies in. */
		bool IsHere(RE::PlayerCharacter& a_player, const RE::TESObjectCELL& a_cell, RE::Actor& a_body)
		{
			if (a_cell.IsInteriorCell())
				return a_body.GetParentCell() == &a_cell;
			const auto* world = a_player.GetWorldspace();
			return world && a_body.GetWorldspace() == world && a_body.GetPosition().GetDistance(a_player.GetPosition()) < 4000.0f;
		}

		/** @brief The game cleans up bodies and ash piles. A ring that was still in one lies in its place then, and stays there for good. */
		void RescueRing(RE::PlayerCharacter& a_player, const RingDrop& a_drop)
		{
			const int state = GetState(a_drop);
			if (state < 1 || state > static_cast<int>(a_drop.placed.size()))
				return;
			auto* body = Forms::Get<RE::Actor>(a_drop.placed[state - 1]);
			auto* ring = Forms::Get<RE::TESObjectARMO>(a_drop.ring);
			auto* cell = a_player.GetParentCell();
			if (!body || !ring || !cell || !cell->IsAttached() || !IsHere(a_player, *cell, *body))
				return;
			if (Has(a_player, ring)) {
				SetState(a_drop, kDelivered);
				return;
			}
			const auto pile = body->extraList.GetAshPileRef();
			const bool isGone = body->IsDisabled() || body->IsDeleted() || body->IsMarkedForDeletion() || (pile && !pile.get());
			const bool hasRing = Has(*body, ring);
			if (hasRing && !isGone)
				return;
			const auto place = body->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 20.0f };
			auto*      data = RE::TESDataHandler::GetSingleton();
			if (!data || !data->CreateReferenceAtLocation(ring, place, {}, cell, a_player.GetWorldspace(), nullptr, nullptr, {}, true, true).get())
				return;
			SetState(a_drop, kDelivered);
			if (hasRing)
				body->RemoveItem(ring, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		}

		/** @brief The Veil has dropped once somebody has taken it. Until then it may be lost with a body that is cleaned up, and the next Maiden has it. */
		void OnVeilMoved(RE::FormID a_holder)
		{
			const auto* holder = RE::TESForm::LookupByID<RE::Actor>(a_holder);
			if (!a_holder || (holder && Forms::GetKind(*holder) == Kind::kMaiden))
				return;
			if (auto* dropped = Forms::Get<RE::TESGlobal>(FormIDs::GL_VeilDropped))
				dropped->value = 1.0f;
		}

		// Motes

		void Leave(RE::Actor& a_mote, RE::FormID a_item)
		{
			auto* item = Forms::Get<RE::TESBoundObject>(a_item);
			Attacks::Note("{} leaves {}", Attacks::Describe(&a_mote), Attacks::Describe(item));
			if (item && a_mote.GetParentCell())
				a_mote.PlaceObjectAtMe(item, false);
		}

		/** @brief What it still owes is kept on the Mote itself, for a save made in its last second. */
		void LeaveEmbers(RE::Actor& a_mote)
		{
			if (!HasBits(a_mote, Rules::kOwesEmber))
				return;
			SetValue(a_mote, kBits, static_cast<float>(GetNumber(a_mote, kBits) & ~Rules::kOwesEmber));
			Leave(a_mote, FormIDs::IN_DeadEmber);
			if (GetNumber(a_mote, kFeedings) >= kLivingFeedings)
				Leave(a_mote, FormIDs::SG_LivingEmber);
		}

		/** @brief Wisps leave no body that could be searched, only an invisible one in the way. */
		void TakeAway(RE::Actor& a_mote)
		{
			const auto* calendar = RE::Calendar::GetSingleton();
			SetValue(a_mote, kGoneSince, std::max(calendar ? calendar->GetDaysPassed() : 0.0f, 0.01f));
			a_mote.Disable();
		}

		/** @brief As the game's own MoveToMyEditorLocation. CommonLib's version goes to the map marker of the place, which is outside. */
		void MoveHome(RE::TESObjectREFR& a_mote)
		{
			RE::NiPoint3 position;
			RE::NiPoint3 angle;
			RE::TESForm* space = nullptr;
			if (!a_mote.GetEditorLocation(position, angle, space, nullptr) || !space)
				return;
			auto* cell = space->As<RE::TESObjectCELL>();
			auto* world = space->As<RE::TESWorldSpace>();
			if (cell && !cell->IsInteriorCell())
				world = std::exchange(cell, nullptr)->GetRuntimeData().worldSpace;
			if (!cell && !world)
				return;
			a_mote.SetPosition(position);
			a_mote.SetAngle(angle);
			a_mote.MoveRefToNewSpace(cell, world);
		}

		void UpdateDeadMotes(float a_frameTime)
		{
			std::erase_if(deadMotes, [&](DeadMote& a_dead) {
				const auto mote = a_dead.mote.get();
				if (!mote || !mote->IsDead())
					return true;
				a_dead.age += a_frameTime;
				const bool isOut = !mote->Is3DLoaded();
				if (isOut || a_dead.age >= kEmberDelay)
					LeaveEmbers(*mote);
				if (!isOut && a_dead.age < kVanishDelay)
					return false;
				TakeAway(*mote);
				return true;
			});
		}

		float GetRespawnDays(const RE::TESObjectCELL& a_cell)
		{
			const auto* location = a_cell.GetLocation();
			const bool  isCleared = location && location->IsCleared();
			auto*       settings = RE::GameSettingCollection::GetSingleton();
			const auto* hours = settings ? settings->GetSetting(isCleared ? "iHoursToRespawnCellCleared" : "iHoursToRespawnCell") : nullptr;
			return (hours ? static_cast<float>(hours->GetInteger()) : isCleared ? 720.0f : 240.0f) / 24.0f;
		}

		bool NeverResets(RE::TESObjectCELL& a_cell)
		{
			const auto* extra = a_cell.extraList.GetByType<RE::ExtraEncounterZone>();
			return extra && extra->zone && extra->zone->data.flags.any(RE::ENCOUNTER_ZONE_DATA::Flag::kNeverResets);
		}

		/** @brief A reset of the place may pass over what is disabled, so a Mote that was taken away gets its new life here, after the same time. */
		void ReturnMotes(RE::TESObjectCELL& a_cell)
		{
			std::vector<RE::NiPointer<RE::Actor>> motes;
			a_cell.ForEachReference([&](RE::TESObjectREFR* a_ref) {
				if (auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr; actor && Forms::GetKind(*actor) == Kind::kMote)
					motes.emplace_back(actor);
				return RE::BSContainer::ForEachResult::kContinue;
			});
			if (motes.empty())
				return;
			const auto* calendar = RE::Calendar::GetSingleton();
			const float today = calendar ? calendar->GetDaysPassed() : 0.0f;
			const float respawnDays = GetRespawnDays(a_cell);
			const bool  neverResets = NeverResets(a_cell);
			for (const auto& mote : motes) {
				if (mote->IsMarkedForDeletion() || mote->IsDeleted())
					continue;
				const float goneSince = GetValue(*mote, kGoneSince);
				if (!mote->IsDisabled()) {
					// Its last seconds were cut off by a save or a door.
					const bool isPending = std::ranges::any_of(deadMotes, [&](const DeadMote& a_dead) { return a_dead.mote == mote->GetHandle(); });
					if (mote->IsDead() && HasBits(*mote, Rules::kDeathHandled) && !isPending) {
						LeaveEmbers(*mote);
						TakeAway(*mote);
					}
					continue;
				}
				if (goneSince <= 0.0f)
					continue;  // Not by us
				if (mote->IsDead()) {
					const auto* base = mote->GetActorBase();
					if (neverResets || !base || !base->Respawns() || today - goneSince < respawnDays)
						continue;
					mote->Resurrect(true, false);
					MoveHome(*mote);
				}
				SetValue(*mote, kFeedings, 0.0f);
				SetValue(*mote, kBits, 0.0f);
				SetValue(*mote, kGoneSince, 0.0f);
				mote->Enable(false);
			}
		}

		// Poisoned weapons

		RE::ExtraPoison* FindPoison(const RE::Actor& a_actor, bool a_left)
		{
			const auto* entry = a_actor.GetEquippedEntryData(a_left);
			const auto* weapon = entry && entry->object ? entry->object->As<RE::TESObjectWEAP>() : nullptr;
			if (!weapon || !entry->extraLists)
				return nullptr;
			for (auto* list : *entry->extraLists) {
				if (auto* poison = list ? list->GetByType<RE::ExtraPoison>() : nullptr)
					return poison;
			}
			return nullptr;
		}

		void UpdatePoisons(RE::PlayerCharacter& a_player)
		{
			for (std::size_t hand = 0; hand < coatings.size(); ++hand) {
				auto& coating = coatings[hand];
				auto* extra = FindPoison(a_player, hand == 1);
				auto* poison = extra && IsOurPoison(GetID(extra->poison)) ? extra->poison : nullptr;
				// Freshly put on: more doses than a moment ago. Perks that strengthen a dose keep their share.
				if (poison && (poison != coating.poison || extra->count > coating.hits)) {
					if (const auto used = std::ranges::find(usedPoisons, poison->GetFormID()); used != usedPoisons.end()) {
						extra->count *= kPoisonHits;
						usedPoisons.erase(used);
					}
				}
				coating.poison = poison;
				coating.hits = poison ? extra->count : 0;
			}
			usedPoisons.clear();
		}

		/** @brief The same black smoke as on a Husk's blade, along the weapon's longest side. */
		void DrawCoatings(RE::PlayerCharacter& a_player, float a_frameTime, Visuals::Frame& a_frame)
		{
			static const std::array<RE::BSFixedString, 2> nodes{ "WEAPON", "SHIELD" };
			const auto* state = a_player.AsActorState();
			for (std::size_t hand = 0; hand < coatings.size(); ++hand) {
				auto& coating = coatings[hand];
				coating.smoke = std::max(0.0f, coating.smoke - a_frameTime * 2.0f);
				if (!coating.poison || !state || !state->IsWeaponDrawn())
					continue;
				const auto* held = a_player.GetEquippedObject(hand == 1);
				const auto* weapon = held ? held->As<RE::TESObjectWEAP>() : nullptr;
				auto*       body = a_player.GetCurrent3D();
				const auto* node = weapon && !weapon->IsBow() && !weapon->IsCrossbow() && body ? body->GetObjectByName(nodes[hand]) : nullptr;
				if (!node)
					continue;
				const auto&        low = weapon->boundData.boundMin;
				const auto&        high = weapon->boundData.boundMax;
				const RE::NiPoint3 size{ static_cast<float>(high.x - low.x), static_cast<float>(high.y - low.y), static_cast<float>(high.z - low.z) };
				const std::size_t  axis = size.x > size.y && size.x > size.z ? 0 : size.z > size.y ? 2 : 1;
				const std::array   ends{ std::array{ low.x, low.y, low.z }[axis], std::array{ high.x, high.y, high.z }[axis] };
				const float        reach = std::abs(ends[0]) > std::abs(ends[1]) ? ends[0] : ends[1];
				if (std::abs(reach) < 15.0f)
					continue;
				RE::NiPoint3 tip{};
				(axis == 0 ? tip.x : axis == 1 ? tip.y : tip.z) = reach;
				auto shape = Shapes::Blade(ToPoint(node->world * (tip * 0.15f)), ToPoint(node->world * tip), coating.poison == records.venom, smokeTime, coating.smoke);
				shape.onPlayer = true;
				a_frame.shapes.push_back(shape);
			}
		}

		// Lantern, veil, spells

		void UpdateLantern(RE::PlayerCharacter& a_player, Visuals::Frame& a_frame)
		{
			static const RE::BSFixedString flame = "TorchFire";
			const bool isLit = records.lantern && a_player.GetEquippedObject(true) == records.lantern;
			SetAbility(a_player, records.lanternAbility, isLit);
			if (!isLit)
				return;
			a_frame.lanternLit = true;
			a_frame.lantern = ToPoint(a_player.GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 80.0f });
			// It is the vanilla torch, which would burn. Both bodies: the player may change the view at any time.
			const auto* current = a_player.GetCurrent3D();
			for (const bool isFirstPerson : { false, true }) {
				auto* body = a_player.Get3D(isFirstPerson);
				auto* node = body ? body->GetObjectByName(flame) : nullptr;
				if (!node)
					continue;
				node->SetAppCulled(true);
				if (body == current)
					a_frame.lantern = ToPoint(node->world.translate);
			}
		}

		void UpdateVeil(RE::PlayerCharacter& a_player)
		{
			if (veilTimer > 0.0f || !a_player.IsInCombat() || a_player.IsDead())
				return;
			const float whole = a_player.GetActorValueMax(RE::ActorValue::kHealth);
			const float health = GetValue(a_player, RE::ActorValue::kHealth);
			if (health <= 0.0f || whole <= 0.0f || health >= whole * kVeilHealth || !FindWorn(a_player, records.veil))
				return;
			veilTimer = kVeilInterval;
			Gameplay::StartEclipse(a_player);
		}

		/** @brief The enemy nearest to where the player looks. */
		RE::NiPointer<RE::Actor> FindSunTarget(RE::PlayerCharacter& a_player)
		{
			RE::NiPointer<RE::Actor> best;
			auto*                    lists = RE::ProcessLists::GetSingleton();
			if (!lists)
				return best;
			const float        pitch = a_player.GetAngleX();
			const float        yaw = a_player.GetAngleZ();
			const RE::NiPoint3 aim{ std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch) };
			float              bestAngle = kSunAim;
			for (const auto& handle : lists->highActorHandles) {
				auto actor = handle.get();
				if (!actor || actor->IsPlayerRef() || actor->IsDead() || actor->IsDisabled() || !actor->Is3DLoaded() || !actor->IsHostileToActor(&a_player))
					continue;
				const auto  offset = actor->GetPosition() - a_player.GetPosition();
				const float distance = offset.Length();
				if (distance < 1.0f || distance > kSunRange)
					continue;
				if (const float angle = offset.Dot(aim) / distance; angle > bestAngle) {
					bestAngle = angle;
					best = std::move(actor);
				}
			}
			return best;
		}

		void OnCast(RE::PlayerCharacter& a_player, RE::FormID a_spell)
		{
			if (a_spell == records.graspingDark) {
				const float        yaw = a_player.GetAngleZ();
				const RE::NiPoint3 forward{ std::sin(yaw), std::cos(yaw), 0.0f };
				if (auto* serpent = Forms::Get<RE::SpellItem>(FormIDs::SP_Serpent_Player))
					Gameplay::StartSerpent(a_player, a_player.GetPosition() + forward * 40.0f, forward, *serpent);
			} else if (a_spell == records.eclipse) {
				Gameplay::StartEclipse(a_player);
			} else if (a_spell == records.staffEnchantment) {
				const auto target = FindSunTarget(a_player);
				Gameplay::StartSun(a_player, target.get(), kSunDamage);
			}
		}

		void OnHit(RE::PlayerCharacter& a_player, RE::FormID a_weapon)
		{
			if (!a_weapon)
				return;
			for (std::size_t hand = 0; hand < coatings.size(); ++hand) {
				if (coatings[hand].poison && GetID(a_player.GetEquippedObject(hand == 1)) == a_weapon)
					coatings[hand].smoke = 1.0f;
			}
		}

		void HandleEvents(RE::PlayerCharacter& a_player)
		{
			std::vector<Event> events;
			{
				const std::scoped_lock lock(eventLock);
				events.swap(pendingEvents);
			}
			for (const auto& event : events) {
				switch (event.type) {
				case Event::Type::kEquip:
					OnRingEquipped(event);
					break;
				case Event::Type::kCast:
					OnCast(a_player, event.form);
					break;
				case Event::Type::kPoisonUsed:
					usedPoisons.push_back(event.form);
					checkTimer = 0.0f;
					break;
				case Event::Type::kRingMoved:
					OnRingMoved(event);
					break;
				case Event::Type::kVeilMoved:
					OnVeilMoved(event.to);
					break;
				case Event::Type::kHit:
					OnHit(a_player, event.form);
					break;
				case Event::Type::kCell:
					if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(event.form))
						ReturnMotes(*cell);
					break;
				}
			}
		}
	}

	void Install()
	{
		static bool installed = false;
		if (std::exchange(installed, true))
			return;
		records.chastity = Forms::Get<RE::TESObjectARMO>(FormIDs::RG_Chastity);
		records.wedding = Forms::Get<RE::TESObjectARMO>(FormIDs::RG_Wedding);
		records.veil = Forms::Get<RE::TESObjectARMO>(FormIDs::HD_MaidensVeil);
		records.lantern = Forms::Get<RE::TESObjectLIGH>(FormIDs::LI_SnuffedLantern);
		records.rime = Forms::Get<RE::AlchemyItem>(FormIDs::AL_BlackRime);
		records.venom = Forms::Get<RE::AlchemyItem>(FormIDs::AL_BlackVenom);
		records.nightSight = Forms::Get<RE::SpellItem>(FormIDs::SP_NightSight);
		records.ringSmoke = Forms::Get<RE::SpellItem>(FormIDs::AB_RingSmoke);
		records.lanternAbility = Forms::Get<RE::SpellItem>(FormIDs::AB_Lantern);
		records.graspingDark = GetID(Forms::Get(FormIDs::SP_GraspingDark));
		records.eclipse = GetID(Forms::Get(FormIDs::SP_EclipsePlayer));
		records.staffEnchantment = GetID(Forms::Get(FormIDs::EN_FallenSun));

		static Sinks sinks;
		if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
			holder->AddEventSink<RE::TESEquipEvent>(&sinks);
			holder->AddEventSink<RE::TESSpellCastEvent>(&sinks);
			holder->AddEventSink<RE::TESContainerChangedEvent>(&sinks);
			holder->AddEventSink<RE::TESHitEvent>(&sinks);
			holder->AddEventSink<RE::TESCellFullyLoadedEvent>(&sinks);
		}
	}

	void Reset()
	{
		{
			const std::scoped_lock lock(eventLock);
			pendingEvents.clear();
		}
		deadMotes.clear();
		coatings = {};
		usedPoisons.clear();
		wearsRing = false;
		refusing = false;
		newestRing = 0;
		removedRing = 0;
		checkTimer = 0.0f;
		rescueTimer = 0.0f;
		veilTimer = 0.0f;
	}

	void Update(float a_frameTime, Visuals::Frame& a_frame)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || !Forms::IsLoaded())
			return;
		smokeTime += a_frameTime;
		veilTimer -= a_frameTime;
		checkTimer -= a_frameTime;
		rescueTimer -= a_frameTime;

		HandleEvents(*player);
		if (checkTimer <= 0.0f) {
			checkTimer = kCheckInterval;
			UpdateRings(*player);
			UpdatePoisons(*player);
			UpdateVeil(*player);
		}
		if (rescueTimer <= 0.0f) {
			rescueTimer = kRescueInterval;
			for (const auto& drop : kDrops)
				RescueRing(*player, drop);
		}
		UpdateDeadMotes(a_frameTime);
		UpdateLantern(*player, a_frame);
		DrawCoatings(*player, a_frameTime, a_frame);
		if (wearsRing)
			a_frame.ringWearer = player->GetFormID();
	}

	void OnDeath(RE::Actor& a_actor, Tier a_tier, bool a_devoured)
	{
		if (a_tier == Tier::kMote || a_tier == Tier::kElderMote) {
			if (!a_devoured)
				SetValue(a_actor, kBits, static_cast<float>(GetNumber(a_actor, kBits) | Rules::kOwesEmber));
			deadMotes.push_back({ a_actor.GetHandle() });
			return;
		}
		if (a_actor.IsSummoned() || a_actor.IsCommandedActor())
			return;  // Conjured or raised from the dead
		RollForRing(a_actor, a_tier);
		if (a_tier == Tier::kMaiden) {
			const auto* dropped = Forms::Get<RE::TESGlobal>(FormIDs::GL_VeilDropped);
			if (dropped && records.veil && dropped->value == 0.0f && !Has(a_actor, records.veil))
				a_actor.AddObjectToContainer(records.veil, nullptr, 1, nullptr);
		}
	}
}
