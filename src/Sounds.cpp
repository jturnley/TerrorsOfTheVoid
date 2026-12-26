#include "Gameplay.h"

namespace Terrors::Sounds
{
	namespace
	{
		/** @brief Every sound the vanilla clips of draugr, wispmother and wisp name that has a version of ours. */
		constexpr std::array kVanilla{
			"NPCDraugrAlcoveExitA",
			"NPCDraugrAlcoveExitB",
			"NPCDraugrAttack",
			"NPCDraugrCombatIdle1HMTauntA",
			"NPCDraugrCombatIdle1HMTauntB",
			"NPCDraugrCombatIdle1HMTauntC",
			"NPCDraugrCombatIdle2GSTauntA",
			"NPCDraugrCombatIdleShieldRally",
			"NPCDraugrVoiceTaunt",
			"NPCWispAmbush",
			"NPCWispAmbush2D",
			"NPCWitchlightAttack",
		};

		/** @brief What an animation graph sends for "SoundPlay.<name>", "SoundStop.<name>" and their like. Not in CommonLib; the game reads exactly these fields. */
		struct BGSAnimSoundEvent
		{
			RE::BSFixedString   action;  // 00
			std::uint64_t       unk08;   // 08
			RE::BSFixedString   unk10;   // 10
			const char*         sound;   // 18 - a BSFixedString whose reference we never touch
			RE::ObjectRefHandle actor;   // 20
		};
		static_assert(offsetof(BGSAnimSoundEvent, sound) == 0x18);
		static_assert(offsetof(BGSAnimSoundEvent, actor) == 0x20);

		using Source = RE::BSTEventSource<BGSAnimSoundEvent>;
		using ProcessEvent = RE::BSEventNotifyControl (*)(void*, BGSAnimSoundEvent*, Source*);

		struct Swap
		{
			RE::BSFixedString vanilla;
			RE::BSFixedString ours;
		};

		// Filled before the hook is in place and never changed, so that animations may be updated on any thread.
		std::vector<Swap> swaps;
		ProcessEvent      original = nullptr;

		bool IsOurs(RE::ObjectRefHandle a_handle)
		{
			const auto ref = a_handle.get();
			const auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
			return actor && Forms::GetKind(*actor) != Kind::kNone;
		}

		RE::BSEventNotifyControl OnAnimSound(void* a_this, BGSAnimSoundEvent* a_event, Source* a_source)
		{
			if (!a_event || !a_event->sound)
				return original(a_this, a_event, a_source);
			// The game keeps one copy of every such name, so comparing addresses is enough, and an unknown layout could only mean no match.
			const char* const vanilla = a_event->sound;
			const auto        swap = std::ranges::find_if(swaps, [&](const Swap& a_swap) { return a_swap.vanilla.data() == vanilla; });
			if (swap == swaps.end() || !IsOurs(a_event->actor))
				return original(a_this, a_event, a_source);
			// The event belongs to the sender's stack. Stopping goes by the same name as starting, so it is swapped alike.
			a_event->sound = swap->ours.data();
			const auto result = original(a_this, a_event, a_source);
			a_event->sound = vanilla;
			return result;
		}

		/** @brief Asks the audio engine for a sound record by EditorID, the way the animations do. */
		bool Exists(const std::string& a_editorID)
		{
			const auto* manager = RE::BSAudioManager::GetSingleton();
			auto* const find = manager ? manager->audioCallbacks.nameIDCallback : nullptr;
			const auto  code = REL::Module::get().segment(REL::Segment::textx);
			const auto  address = reinterpret_cast<std::uintptr_t>(find);
			if (address < code.address() || address >= code.address() + code.size())
				return false;
			const RE::BSISoundDescriptor* descriptor = nullptr;
			return find(a_editorID.c_str(), descriptor) && descriptor;
		}
	}

	void Install()
	{
		if (original)
			return;
		for (const char* name : kVanilla) {
			// The animations name the draugr's old sound markers; the records behind them, which ours copy, have "SD" at the end.
			for (const auto& candidate : { std::string("TOTV_SD_") + name, std::string("TOTV_SD_") + name + "SD" }) {
				if (Exists(candidate)) {
					swaps.push_back({ name, candidate });
					break;
				}
			}
			if (swaps.empty() || swaps.back().vanilla != name)
				logger::warn("No sound of ours for {}; void creatures keep the vanilla one", name);
		}
		if (swaps.empty())
			return;
		REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_BGSAnimSoundStateManager[0] };
		// The hook may run on another thread as soon as it is in place: the way on has to be known before.
		original = reinterpret_cast<ProcessEvent>(reinterpret_cast<const std::uintptr_t*>(vtable.address())[1]);
		vtable.write_vfunc(1, OnAnimSound);
		logger::info("{} of {} animation sounds are ours", swaps.size(), kVanilla.size());
	}
}
