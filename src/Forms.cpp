#include "Gameplay.h"

#include "FormIDs.h"

namespace Terrors::Forms
{
	namespace
	{
		constexpr auto kPlugin = "TerrorsOfTheVoid.esp"sv;

		struct TierKeyword
		{
			RE::FormID     localID;
			Tier           tier;
			RE::BGSKeyword* keyword = nullptr;
		};

		const RE::TESRace*          huskRace = nullptr;
		const RE::TESRace*          maidenRace = nullptr;
		const RE::TESRace*          moteRace = nullptr;
		std::array<TierKeyword, 8>  tiers{ {
			{ FormIDs::KW_TierHusk, Tier::kHusk },
			{ FormIDs::KW_TierShadow, Tier::kShadow },
			{ FormIDs::KW_TierSpectre, Tier::kSpectre },
			{ FormIDs::KW_TierKing, Tier::kKing },
			{ FormIDs::KW_TierMaiden, Tier::kMaiden },
			{ FormIDs::KW_TierQueen, Tier::kQueen },
			{ FormIDs::KW_TierMote, Tier::kMote },
			{ FormIDs::KW_TierElderMote, Tier::kElderMote },
		} };
		std::atomic<bool>           loaded = false;
		RE::FormID                  prefix = 0;  // What the load order adds to our local IDs; finding the plugin by name each time is slow
	}

	bool Load()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		prefix = data ? data->LookupFormID(0, kPlugin) : 0;
		huskRace = Get<RE::TESRace>(FormIDs::HuskRace);
		maidenRace = Get<RE::TESRace>(FormIDs::MaidenRace);
		moteRace = Get<RE::TESRace>(FormIDs::MoteRace);
		for (auto& tier : tiers)
			tier.keyword = Get<RE::BGSKeyword>(tier.localID);
		if (!huskRace || !maidenRace || !moteRace) {
			logger::error("{} is not active or does not match this DLL; there are no void creatures", kPlugin);
			return false;
		}
		loaded = true;
		return true;
	}

	bool IsLoaded()
	{
		return loaded;
	}

	RE::TESForm* Get(RE::FormID a_localID)
	{
		return prefix ? RE::TESForm::LookupByID(prefix + a_localID) : nullptr;
	}

	Kind GetKind(const RE::Actor& a_actor)
	{
		if (!loaded)
			return Kind::kNone;
		const auto* race = a_actor.GetRace();
		if (!race)
			return Kind::kNone;
		return race == huskRace ? Kind::kHusk : race == maidenRace ? Kind::kMaiden : race == moteRace ? Kind::kMote : Kind::kNone;
	}

	Tier GetTier(const RE::Actor& a_actor)
	{
		const auto kind = GetKind(a_actor);
		if (kind == Kind::kNone)
			return Tier::kNone;
		if (const auto* base = a_actor.GetActorBase()) {
			for (const auto& tier : tiers) {
				if (tier.keyword && base->HasKeyword(tier.keyword))
					return tier.tier;
			}
		}
		return kind == Kind::kHusk ? Tier::kHusk : kind == Kind::kMaiden ? Tier::kMaiden : Tier::kMote;
	}
}
