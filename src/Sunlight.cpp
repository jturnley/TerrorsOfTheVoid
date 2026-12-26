#include "Sunlight.h"

namespace Terrors::Sunlight
{
	namespace
	{
		std::unordered_set<const RE::TESForm*> sunEffects;
		std::set<std::string, std::less<>>     sunNames;        // Of those effects, in the game's language
		std::string                            retribution;     // "Meridia's Retribution", in the game's language
		const RE::TESForm*                     dawnbreaker = nullptr;
		constexpr float                        kDawnbreakerDamage = 20.0f;  // Its fire is Meridia's light

		void Add(const RE::EffectSetting* a_effect)
		{
			if (!a_effect)
				return;
			sunEffects.insert(a_effect);
			if (const char* name = a_effect->GetFullName(); name && *name)
				sunNames.emplace(name);
		}

		/** @brief The enchantment on every Dawnbreaker, also on the ones other mods make. */
		bool IsMeridias(const RE::MagicItem& a_magic)
		{
			return !retribution.empty() && std::ranges::any_of(a_magic.effects, [](const RE::Effect* a_effect) {
				const char* name = a_effect && a_effect->baseEffect ? a_effect->baseEffect->GetFullName() : nullptr;
				return name && retribution == name;
			});
		}

		/** @brief The enchantment of a weapon or an explosion; for a weapon in a hand of a_wielder, also one of the player's own making. */
		const RE::MagicItem* GetMagic(const RE::TESForm& a_source, RE::Actor* a_wielder)
		{
			if (const auto* magic = a_source.As<RE::MagicItem>())
				return magic;
			if (const auto* explosion = a_source.As<RE::BGSExplosion>())
				return explosion->formEnchanting;
			const auto* weapon = a_source.As<RE::TESObjectWEAP>();
			if (!weapon)
				return nullptr;
			for (const bool left : { false, true }) {
				const auto* entry = a_wielder ? a_wielder->GetEquippedEntryData(left) : nullptr;
				if (entry && entry->object == weapon) {
					if (const auto* enchantment = entry->GetEnchantment())
						return enchantment;
				}
			}
			return weapon->formEnchanting;
		}
	}

	void Load()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!data)
			return;
		// DLC1SunDamageFFAimed, its area version, Auriel's Bow with its arrows, and the Dawnguard Rune Axe.
		for (const RE::FormID id : { 0x003F50, 0x00844B, 0x015710, 0x015711, 0x015719, 0x01571B, 0x01A187, 0x01A188, 0x016696 })
			Add(data->LookupForm<RE::EffectSetting>(id, "Dawnguard.esm"));
		// DLC1SunCloakDmg: what Stendarr's Aura does to those who come close.
		if (const auto* cloak = data->LookupForm<RE::SpellItem>(0x008A60, "Dawnguard.esm")) {
			for (const auto* effect : cloak->effects) {
				if (effect)
					Add(effect->baseEffect);
			}
		}
		dawnbreaker = data->LookupForm(0x04E4EE, "Skyrim.esm");
		if (const auto* effect = data->LookupForm<RE::EffectSetting>(0x0FEE38, "Skyrim.esm"); effect && effect->GetFullName())
			retribution = effect->GetFullName();
	}

	bool IsSun(const RE::EffectSetting* a_effect)
	{
		if (!a_effect)
			return false;
		if (sunEffects.contains(a_effect))
			return true;
		using Archetype = RE::EffectArchetypes::ArchetypeID;
		if (!a_effect->IsDetrimental() || a_effect->data.primaryAV != RE::ActorValue::kHealth ||
		    !(a_effect->HasArchetype(Archetype::kValueModifier) || a_effect->HasArchetype(Archetype::kDualValueModifier)))
			return false;
		if (a_effect->IsHostile() && a_effect->data.associatedSkill == RE::ActorValue::kRestoration)
			return true;
		// Mods that add sun damage give it their own keyword (MAG_MagicDamageSun and its kind) or the name the game uses.
		if (a_effect->ContainsKeywordString("DamageSun") || a_effect->ContainsKeywordString("SunDamage"))
			return true;
		const char* name = a_effect->GetFullName();
		return name && sunNames.contains(std::string_view(name));
	}

	float GetDamage(const RE::TESForm* a_source, RE::Actor* a_wielder, RE::Actor* a_target)
	{
		if (!a_source)
			return 0.0f;
		const auto* magic = GetMagic(*a_source, a_wielder);
		if (a_source == dawnbreaker || (magic && IsMeridias(*magic)))
			return kDawnbreakerDamage;
		if (const auto* weapon = a_source->As<RE::TESObjectWEAP>(); weapon && dawnbreaker && weapon->templateWeapon == dawnbreaker)
			return kDawnbreakerDamage;
		if (!magic)
			return 0.0f;

		float written = 0.0f;
		for (const auto* effect : magic->effects) {
			// The Rune Axe lists one effect for every count of kills; only one of them is true.
			if (effect && IsSun(effect->baseEffect) && (!a_target || effect->conditions.IsTrue(a_target, a_wielder ? a_wielder : a_target)))
				written += std::max(effect->GetMagnitude(), 1.0f) * static_cast<float>(std::max(effect->GetDuration(), 1u));
		}
		auto* target = written > 0.0f && a_target ? a_target->AsMagicTarget() : nullptr;
		if (!target)
			return written;
		// Several casts can burn at once: every effect of the spell counts once, at its strongest.
		std::map<const RE::Effect*, float> effects;
		target->VisitActiveEffects([&](RE::ActiveEffect* a_effect) {
			// An effect whose conditions do not hold is on the list as well, inactive.
			using Flag = RE::ActiveEffect::Flag;
			if (a_effect && a_effect->spell == magic && !a_effect->flags.any(Flag::kInactive) && IsSun(a_effect->GetBaseObject())) {
				auto& strongest = effects[a_effect->effect];
				strongest = std::max(strongest, std::abs(a_effect->magnitude) * std::max(a_effect->duration, 1.0f));  // Some burn on for a while
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		float arrived = 0.0f;
		for (const auto& [effect, damage] : effects)
			arrived += damage;
		return arrived > 0.0f ? arrived : written;
	}

	bool HasAura(RE::Actor& a_actor)
	{
		auto* target = a_actor.AsMagicTarget();
		bool  found = false;
		if (!target)
			return false;
		target->VisitActiveEffects([&](RE::ActiveEffect* a_effect) {
			using Flag = RE::ActiveEffect::Flag;
			const auto* effect = a_effect ? a_effect->GetBaseObject() : nullptr;
			if (!effect || !effect->HasArchetype(RE::EffectArchetypes::ArchetypeID::kCloak) || a_effect->flags.any(Flag::kInactive, Flag::kDispelled))
				return RE::BSContainer::ForEachResult::kContinue;
			const auto* spell = effect->data.associatedForm ? effect->data.associatedForm->As<RE::MagicItem>() : nullptr;
			found = GetDamage(spell) > 0.0f;
			return found ? RE::BSContainer::ForEachResult::kStop : RE::BSContainer::ForEachResult::kContinue;
		});
		return found;
	}
}
