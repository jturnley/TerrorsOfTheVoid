using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Assets;
using Mutagen.Bethesda.Plugins.Cache;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;
using Mutagen.Bethesda.Skyrim.Assets;
using Noggog;
using Archetype = Mutagen.Bethesda.Skyrim.MagicEffectArchetype.TypeEnum;

// The creatures themselves: races, looks, weapons, attacks, voices and NPCs. Each record is a copy of the vanilla creature's own, changed where
// docs/DESIGN.md says so. What a record cannot do, the DLL does.
static partial class Builder
{
	static partial void BuildCreatures()
	{
		BuildKeywordsAndFaction();
		BuildLooks();
		BuildSounds();
		BuildDamage();
		BuildPerk();
		BuildAbilities();
		BuildRaces();
		BuildWeapons();
		BuildHusks();
		BuildMaidensAndMotes();
	}

	// ---- Keywords and faction

	static void BuildKeywordsAndFaction()
	{
		foreach (var name in new[] { "VoidCreature", "TierHusk", "TierShadow", "TierSpectre", "TierKing", "TierMaiden", "TierQueen", "TierMote", "TierElderMote",
			"Gloom", "VoidDamage", "Cold", "Poison" })
			Add(mod.Keywords, "KW_" + name).Color = Color.FromArgb(0, 0, 0, 0);

		var faction = Add(mod.Factions, "FA_VoidCreatures");
		faction.Name = Text("Creatures of the Void", "Порождения Пустоты");
		faction.Flags = Faction.FactionFlag.HiddenFromPC;
		var relation = new Relation { Reaction = CombatReaction.Ally };
		relation.Target.SetTo(faction);
		faction.Relations.Add(relation);
	}

	// ---- Black textures and smoke

	const string Textures = @"TerrorsOfTheVoid\";

	/** Every slot is ours, so that nothing of the vanilla material is left to shine, reflect or glow. */
	static void BlackTexture(string editorId, string diffuse)
	{
		var set = Add(mod.TextureSets, editorId);
		set.Diffuse = new AssetLink<SkyrimTextureAssetType>(Textures + diffuse);
		set.NormalOrGloss = new AssetLink<SkyrimTextureAssetType>(Textures + "flat_n.dds");
		set.EnvironmentMaskOrSubsurfaceTint = new AssetLink<SkyrimTextureAssetType>(Textures + "none.dds");
		set.GlowOrDetailMap = new AssetLink<SkyrimTextureAssetType>(Textures + "none.dds");
		set.Environment = new AssetLink<SkyrimTextureAssetType>(Textures + "black_e.dds");
		set.BacklightMaskOrSpecular = new AssetLink<SkyrimTextureAssetType>(Textures + "none.dds");
		set.Flags = 0;
	}

	/**
	 * Paints a model's shapes in their order in the mesh. The game goes by that number: the vanilla horses' coats name shapes that do not exist. So the
	 * numbers go a little beyond the vanilla mesh where common replacements of it have more shapes.
	 */
	static void Dress(Model? model, params (string Texture, string Shape)[] shapes)
	{
		if (model == null)
			return;
		model.AlternateTextures = new ExtendedList<AlternateTexture>();
		for (var i = 0; i < shapes.Length; ++i)
		{
			var texture = new AlternateTexture { Index = i, Name = shapes[i].Shape };
			texture.NewTexture.SetTo(Id(shapes[i].Texture));
			model.AlternateTextures.Add(texture);
		}
	}

	static (string, string)[] Black(params string[] shapes) => shapes.Select(shape => ("TX_Black", shape)).ToArray();

	/**
	 * Smoke from the game's own dark smoke (Shadowmere's). It is mixed in by its alpha instead of being added, so black smoke darkens what is behind it.
	 * Its palette is left out: it has bright colours too, and mods change it.
	 */
	static EffectShader Smoke(string editorId, float count, float lifetime, float fromSize, float toSize, float along, float rise, float strength)
	{
		var smoke = Copy(mod.EffectShaders, VanillaRecord<IEffectShaderGetter>("ShadowmereTransFXS"), editorId);
		smoke.MembranePaletteTexture = null;
		smoke.ParticlePaletteTexture = null;
		smoke.Flags = EffectShader.Flag.NoMembraneShader;
		smoke.ParticleBirthRampUpTime = 0.5f;
		smoke.ParticleFullBirthRatio = count;
		smoke.ParticlePeristentCount = count;
		smoke.ParticleLifetime = lifetime;
		smoke.ParticleLifetimePlusMinus = lifetime * 0.2f;
		smoke.ParticleScaleKey1 = fromSize;
		smoke.ParticleScaleKey2 = toSize;
		smoke.ParticleInitialSpeedAlongNormal = along;
		smoke.ParticleInitialSpeedAlongNormalPlusMinus = along * 0.5f;
		smoke.ParticleAcceleration3 = rise;
		smoke.ColorKey1 = smoke.ColorKey2 = smoke.ColorKey3 = Color.FromArgb(0, 0, 0, 0);
		smoke.ColorKey1Alpha = 0;
		smoke.ColorKey2Alpha = strength;
		smoke.ColorKey3Alpha = 0;
		smoke.ColorKey2Time = 0.35f;
		return smoke;
	}

	static void BuildLooks()
	{
		BlackTexture("TX_Black", "black.dds");
		BlackTexture("TX_BlackRags", "draugr_armor.dds");
		BlackTexture("TX_BlackCloth", "wisp_cloth.dds");
		BlackTexture("TX_BlackArrow", "draugr_arrow.dds");
		BlackTexture("TX_Mote", "mote.dds");

		Smoke("EF_VoidSmoke", 30, 1.6f, 12, 45, 5, 10, 0.7f);
		Smoke("EF_GloomSmoke", 10, 1.2f, 6, 24, 3, 6, 0.5f);
		Smoke("EF_ColdBlade", 22, 1.0f, 2, 9, 2, 4, 0.8f);
		// Drops instead of smoke: small, and they fall.
		Smoke("EF_PoisonBlade", 18, 0.8f, 1.5f, 3, 0, -60, 0.9f);

		var hit = Smoke("EF_VoidHit", 60, 0.7f, 10, 40, 25, 5, 0.9f);
		hit.ParticleBirthRampUpTime = 0.05f;
		hit.ParticleFullBirthTime = 0.2f;
		hit.ParticleBirthRampDownTime = 0.2f;
		hit.ParticlePeristentCount = 0;

		// The Acolyte priests fall apart into dark flakes; ours without the last flash of light and its sound.
		var death = Copy(mod.EffectShaders, VanillaRecord<IEffectShaderGetter>("DLC2AcolytePriestDisintegrate01FXS"), "EF_VoidDeath");
		death.FillColorKey1 = death.FillColorKey2 = death.FillColorKey3 = Color.FromArgb(0, 0, 0, 0);
		death.ColorKey1 = death.ColorKey2 = death.ColorKey3 = Color.FromArgb(0, 0, 0, 0);
		death.EdgeEffectColor = Color.FromArgb(0, 0, 0, 0);
		death.EdgeColor = Color.FromArgb(0, 0, 0, 0);
		death.MembranePaletteTexture = null;
		death.ParticlePaletteTexture = null;
		death.AmbientSound.SetToNull();

		var ash = Copy(mod.Activators, VanillaRecord<IActivatorGetter>("DefaultAshPileGhostBlack"), "AC_BlackAsh");
		ash.Name = Text("Black Ash", "Чёрный пепел");
		ash.ActivateTextOverride = Text("Search", "Обыскать");
	}

	// ---- Voices and sounds

	/** Ours is TOTV_SD_ and the vanilla EditorID; the DLL swaps the sounds in the animations by that name. */
	static readonly string[] SoundNames =
	{
		"NPCDraugrAttackSD", "NPCDraugrAwareSD", "NPCDraugrInjuredSD", "NPCDraugrDeathSD", "NPCDraugrConsciousLP", "NPCDraugrVoiceTaunt",
		"NPCDraugrCombatIdle1HMTauntA", "NPCDraugrCombatIdle1HMTauntB", "NPCDraugrCombatIdle1HMTauntC", "NPCDraugrCombatIdle2GSTauntA",
		"NPCDraugrCombatIdleShieldRally", "NPCDraugrAlcoveExitASD", "NPCDraugrAlcoveExitBSD", "NPCDraugrFootWalkLSD", "NPCDraugrFootWalkRSD", "FXMeleeDraugrSD",
		"NPCWispAttack", "NPCWispInjured", "NPCWispDeath", "NPCWispConsciousLP", "NPCWispAmbush", "NPCWispAmbush2D",
		"NPCWitchlightAttack", "NPCWitchlightInjured", "NPCWitchlightDeath", "NPCWitchlightConsciousLP"
	};

	static void BuildSounds()
	{
		var data = Path.Combine(sourceFolder, "..", "..", "data");
		var files = Directory.GetFiles(Path.Combine(data, "Sound"), "totv_*.wav", SearchOption.AllDirectories)
			.ToDictionary(file => Path.GetFileName(file)["totv_".Length..].ToLowerInvariant(), file => Path.GetRelativePath(data, file).Replace('/', '\\'));
		var used = new HashSet<string>();
		foreach (var name in SoundNames)
		{
			var sound = Copy(mod.SoundDescriptors, VanillaRecord<ISoundDescriptorGetter>(name), "SD_" + name);
			for (var i = 0; i < sound.SoundFiles.Count; ++i)
			{
				var file = Path.GetFileName(sound.SoundFiles[i].GivenPath).ToLowerInvariant();
				if (!files.TryGetValue(file, out var ours))
					throw new Exception($"no sound of ours for {file} of {name}");
				used.Add(file);
				sound.SoundFiles[i] = new AssetLink<SkyrimSoundAssetType>(@"Data\" + ours);
			}
			// The taunts are for the two draugr races only.
			for (var i = sound.Conditions.Count - 1; i >= 0; --i)
				if (sound.Conditions[i].Data is GetIsRaceConditionData)
					sound.Conditions.RemoveAt(i);
		}
		if (used.Count != files.Count)
			throw new Exception("sounds without a record: " + string.Join(", ", files.Keys.Except(used)));

		BuildVoice("Husk", "CreatureDialogueDraugr", ("DETH", "NPCDraugrDeathSD"), ("HIT_", "NPCDraugrInjuredSD"), ("NOTA", "NPCDraugrAwareSD"));
		BuildVoice("Maiden", "CreatureDialogueWisp", ("DETH", "NPCWispDeath"), ("HIT_", "NPCWispInjured"));
		BuildVoice("Mote", "CreatureDialogueWitchlight", ("DETH", "NPCWitchlightDeath"), ("HIT_", "NPCWitchlightInjured"));
		// The draugr's battle cries are in a quest shared with every other voice.
		BuildCry("Husk", FormKey.Factory("04C592:Skyrim.esm"), "NPCDraugrAttackSD", "NPCDraugrAttackSD", "NPCDraugrVoiceTaunt");

		BuildIdleSound("Husk", "AudioTemplateDraugr", "NPCDraugrConsciousLP");
		BuildIdleSound("Maiden", "AudioTemplateWisp", "NPCWispConsciousLP");
		BuildIdleSound("Mote", "AudioTemplateWitchlight", "NPCWitchlightConsciousLP");

		// Blows of the bare hand, and steps.
		var flesh = Copy(mod.Impacts, VanillaRecord<IImpactGetter>("FXMeleeDraugrFlesh"), "IM_HuskFlesh");
		flesh.Sound1.SetTo(Id("SD_FXMeleeDraugrSD"));
		var blows = Copy(mod.ImpactDataSets, VanillaRecord<IImpactDataSetGetter>("FXMeleeDraugrImpactSet"), "IS_HuskBlows");
		foreach (var impact in blows.Impacts.Where(i => i.Impact.FormKey == Vanilla<IImpactGetter>("FXMeleeDraugrFlesh")))
			impact.Impact.SetTo(flesh);

		var steps = Copy(mod.FootstepSets, VanillaRecord<IFootstepSetGetter>("NPCDraugrFootWalkFootstepSet"), "FS_Husk");
		foreach (var side in new[] { "L", "R" })
		{
			var ground = Copy(mod.Impacts, VanillaRecord<IImpactGetter>($"NPCDraugrFootWalkDirt{side}Impact"), "IM_HuskStep" + side);
			ground.Sound1.SetTo(Id($"SD_NPCDraugrFootWalk{side}SD"));
			var grounds = Copy(mod.ImpactDataSets, VanillaRecord<IImpactDataSetGetter>($"NPCDraugrFootWalk{side}ImpactSet"), "IS_HuskStep" + side);
			foreach (var impact in grounds.Impacts)
				impact.Impact.SetTo(ground);
			var vanillaStep = VanillaRecord<IFootstepGetter>($"NPCDraugrFootWalk{side}Footstep");
			var step = Copy(mod.Footsteps, vanillaStep, "FT_Husk" + side);
			step.ImpactDataSet.SetTo(grounds);
			foreach (var list in new[] { steps.WalkForwardFootsteps, steps.RunForwardFootsteps, steps.WalkForwardAlternateFootsteps,
				steps.RunForwardAlternateFootsteps, steps.WalkForwardAlternateFootsteps2 })
				for (var i = 0; i < list.Count; ++i)
					if (list[i].FormKey == vanillaStep.FormKey)
						list[i] = step.ToLink();
		}
	}

	static ConditionFloat IsVoice(FormKey voice)
	{
		var data = new GetIsVoiceTypeConditionData();
		data.VoiceTypeOrList.Link.SetTo(voice);
		return Is(data, 1);
	}

	/** A voice of its own with a copy of the vanilla creature's quest that makes it cry out. The quest runs from the start of the game (see WriteSequence). */
	static void BuildVoice(string creature, string vanillaQuest, params (string Subtype, string Sound)[] cries)
	{
		var voice = Add(mod.VoiceTypes, "VT_" + creature);
		var source = VanillaRecord<IQuestGetter>(vanillaQuest);
		var quest = Copy(mod.Quests, source, "QU_Voice" + creature);
		quest.Name = null;
		quest.DialogConditions.Clear();
		quest.DialogConditions.Add(IsVoice(voice.FormKey));

		var topics = masters.SelectMany(m => m.DialogTopics).Where(t => t.Quest.FormKey == source.FormKey).ToList();
		foreach (var (subtype, sound) in cries)
			CopyCry(creature, topics.First(t => t.SubtypeName.Type == subtype), subtype.TrimEnd('_'), sound);
	}

	static void BuildCry(string creature, FormKey topic, params string[] sounds) =>
		CopyCry(creature, vanilla.Resolve<IDialogTopicGetter>(topic), "Attack", sounds);

	static void CopyCry(string creature, IDialogTopicGetter source, string name, params string[] sounds)
	{
		var topic = Copy(mod.DialogTopics, source, $"DT_{creature}_{name}");
		topic.Quest.SetTo(Id("QU_Voice" + creature));
		topic.Responses.Clear();
		var number = 0;
		foreach (var sound in sounds)
		{
			var line = new DialogResponses(ids.GetNextFormKey(Name($"DI_{creature}_{name}{++number}")), SkyrimRelease.SkyrimSE)
			{
				EditorID = Name($"DI_{creature}_{name}{number}"),
				Flags = source.Responses[0].Flags?.DeepCopy(),
				FavorLevel = source.Responses[0].FavorLevel
			};
			if (sounds.Length > 1)
				line.Flags = new DialogResponseFlags { Flags = DialogResponses.Flag.Random | (line.Flags?.Flags ?? 0) };
			var response = source.Responses[0].Responses[0].DeepCopy();
			response.Text = Text(" ", " ");
			response.Sound.SetTo(Id("SD_" + sound));
			line.Responses.Add(response);
			line.Conditions.Add(IsVoice(Id("VT_" + creature)));
			topic.Responses.Add(line);
		}
	}

	static void BuildIdleSound(string creature, string vanillaTemplate, string sound)
	{
		var template = Copy(mod.Npcs, VanillaRecord<INpcGetter>(vanillaTemplate), "AT_" + creature);
		template.Name = null;
		template.Voice.SetTo(Id("VT_" + creature));
		foreach (var entry in ((NpcSoundTypes)template.Sound!).Types.SelectMany(t => t.Sounds))
			entry.Sound.SetTo(Id("SD_" + sound));
	}

	// ---- Conditions

	static ConditionFloat Is(ConditionData data, float value, CompareOperator compare = CompareOperator.EqualTo, Condition.Flag flags = 0) =>
		new() { Data = data, ComparisonValue = value, CompareOperator = compare, Flags = flags };

	/** The one it runs on has no light: neither a torch in hand (our lantern sheds darkness and does not count) nor Candlelight. */
	static IEnumerable<Condition> HasNoLight()
	{
		const float torch = 11;
		var hand = new GetEquippedItemTypeConditionData { ItemSource = CastSource.Left };
		yield return Is(hand, torch, CompareOperator.NotEqualTo, Condition.Flag.OR);
		var lantern = new GetEquippedConditionData();
		lantern.ItemOrList.Link.SetTo(Id("LI_SnuffedLantern"));
		yield return Is(lantern, 1);
		var candle = new HasMagicEffectConditionData();
		candle.MagicEffect.Link.SetTo(Vanilla<IMagicEffectGetter>("LightFFSelf"));
		yield return Is(candle, 0);
	}

	static ConditionFloat HasKeyword(FormKey keyword, float value)
	{
		var data = new HasKeywordConditionData();
		data.Keyword.Link.SetTo(keyword);
		return Is(data, value);
	}

	// ---- Attacks

	/** Harm of ours, resisted by magic resistance. Only damage carries the keyword for the Gloom bonus. */
	static MagicEffect Harm(string editorId, TargetType target, ActorValue value, string english, string russian, string description, string russianDescription)
	{
		var isDamage = value == ActorValue.Health;
		var effect = Add(mod.MagicEffects, editorId);
		effect.Name = Text(english, russian);
		effect.Description = Text(description, russianDescription);
		effect.MenuDisplayObject.SetTo(Vanilla<IStaticGetter>("MagicHatMarker"));
		// Slows give back what they took, like the vanilla ones.
		effect.Archetype = isDamage ? new MagicEffectArchetype(Archetype.ValueModifier) { ActorValue = value } : new MagicEffectPeakValueModArchetype { ActorValue = value };
		effect.CastType = CastType.FireAndForget;
		effect.TargetType = target;
		effect.Flags = MagicEffect.Flag.Hostile | MagicEffect.Flag.Detrimental | MagicEffect.Flag.NoArea |
			(isDamage ? MagicEffect.Flag.PowerAffectsMagnitude | MagicEffect.Flag.NoRecast : MagicEffect.Flag.Recover | MagicEffect.Flag.NoDeathDispel);
		effect.MagicSkill = ActorValue.None;
		effect.ResistValue = ActorValue.ResistMagic;
		effect.SecondActorValue = ActorValue.None;
		effect.BaseCost = 1;
		effect.DualCastScale = 1;
		effect.CastingSoundLevel = SoundLevel.Loud;
		effect.HitShader.SetTo(Id(isDamage ? "EF_VoidHit" : "EF_GloomSmoke"));
		effect.Keywords = new() { (isDamage ? Id("KW_VoidDamage") : Vanilla<IKeywordGetter>("MagicSlow")).ToLink<IKeywordGetter>() };
		return effect;
	}

	static Effect Dose(FormKey effect, float magnitude, int duration = 0)
	{
		var dose = new Effect { Data = new EffectData { Magnitude = magnitude, Duration = duration } };
		dose.BaseEffect.SetTo(effect);
		return dose;
	}

	static Spell Attack(string editorId, TargetType target, string english, string russian, params Effect[] effects)
	{
		var spell = Add(mod.Spells, editorId);
		spell.Name = Text(english, russian);
		spell.Description = Text("", "");
		spell.MenuDisplayObject.SetTo(Vanilla<IStaticGetter>("MagicHatMarker"));
		spell.EquipmentType.SetTo(Vanilla<IEquipTypeGetter>("EitherHand"));
		spell.Type = SpellType.Spell;
		spell.CastType = CastType.FireAndForget;
		spell.TargetType = target;
		spell.Flags = SpellDataFlag.ManualCostCalc | SpellDataFlag.NoDualCastModification;
		spell.Effects.AddRange(effects);
		return spell;
	}

	/** Dark hands and their sounds, of the vanilla fear spells. */
	static void DressHands(MagicEffect effect)
	{
		var fear = VanillaRecord<IMagicEffectGetter>("InfluenceConfDownFFAimed");
		effect.CastingArt.SetTo(fear.CastingArt.FormKey);
		effect.Sounds = new ExtendedList<MagicEffectSound>(fear.Sounds!.Select(s => s.DeepCopy()));
	}

	/** A spell of the Maiden's that only fires: what follows is the DLL's. The score makes her cast it as soon as the DLL has given it to her. */
	static void Signal(string editorId, string english, string russian)
	{
		var effect = Add(mod.MagicEffects, "ME_" + editorId);
		effect.Name = Text(english, russian);
		effect.Description = Text("", "");
		effect.MenuDisplayObject.SetTo(Vanilla<IStaticGetter>("MagicHatMarker"));
		effect.Archetype = new MagicEffectArchetype(Archetype.Script) { ActorValue = ActorValue.None };
		effect.CastType = CastType.FireAndForget;
		effect.TargetType = TargetType.Self;
		effect.Flags = MagicEffect.Flag.Recover | MagicEffect.Flag.NoArea | MagicEffect.Flag.NoMagnitude | MagicEffect.Flag.NoDuration | MagicEffect.Flag.HideInUI;
		effect.MagicSkill = effect.ResistValue = effect.SecondActorValue = ActorValue.None;
		effect.DualCastScale = 1;
		effect.CastingSoundLevel = SoundLevel.Loud;
		effect.ScriptEffectAIScore = 1000000;
		effect.ScriptEffectAIDelayTime = 5;
		DressHands(effect);
		var spell = Attack("SP_" + editorId, TargetType.Self, english, russian, Dose(effect.FormKey, 0));
		spell.EquipmentType.SetTo(Vanilla<IEquipTypeGetter>("RightHand"));
		spell.ChargeTime = 1.3f;
	}

	static void BuildDamage()
	{
		var gloom = Harm("ME_Gloom", TargetType.Touch, ActorValue.Magicka, "Gloom", "Мрак",
			"Drains <mag> points of Magicka and Stamina per second for <dur> seconds, and creatures of the Void hurt you more. A torch or Candlelight stops it.",
			"Вытягивает <mag> ед. магии и запаса сил в секунду в течение <dur> сек., а порождения Пустоты ранят сильнее. Факел или «Свет свечи» прекращает действие.");
		// One effect for both values. The DLL takes the last Gloom away before it casts a new one: "Dispel with Keywords" spares effects of the same spell.
		gloom.Archetype = new MagicEffectArchetype(Archetype.DualValueModifier) { ActorValue = ActorValue.Magicka };
		gloom.SecondActorValue = ActorValue.Stamina;
		gloom.SecondActorValueWeight = 1;
		gloom.Flags = MagicEffect.Flag.Hostile | MagicEffect.Flag.Detrimental | MagicEffect.Flag.NoArea | MagicEffect.Flag.FXPersist;
		gloom.Keywords = new() { Id("KW_Gloom").ToLink<IKeywordGetter>() };
		var gloomDose = Dose(gloom.FormKey, 3, 6);
		gloomDose.Conditions.AddRange(HasNoLight());
		Attack("SP_Gloom", TargetType.Touch, "Gloom", "Мрак", gloomDose);

		const string pain = "Causes <mag> points of magic damage.", painRussian = "Наносит <mag> ед. урона магией.";
		var damage = Harm("ME_VoidDamage", TargetType.Touch, ActorValue.Health, "Void", "Пустота", pain, painRussian).FormKey;
		var slow = Harm("ME_VoidSlow", TargetType.Touch, ActorValue.SpeedMult, "Grasped by the Dark", "Хватка тьмы",
			"Slows by <mag>% for <dur> seconds.", "Замедляет на <mag>% на <dur> сек.").FormKey;

		// The vanilla stagger, which magic resistance leaves alone; ours without the flag that lets perks for spells make it stronger.
		var staggering = Copy(mod.MagicEffects, VanillaRecord<IMagicEffectGetter>("StaggerAttackFFContact"), "ME_Stagger");
		staggering.Name = Text("Stagger", "Пошатывание");
		staggering.Flags &= ~MagicEffect.Flag.PowerAffectsMagnitude;
		staggering.MagicSkill = ActorValue.None;
		var stagger = staggering.FormKey;

		// The perk asks whether a spell holds an effect with KW_VoidDamage and then strengthens all of its effects. So a slow or a stagger never shares
		// a spell with damage: the DLL casts these two after the hit.
		Attack("SP_SerpentSlow", TargetType.Touch, "Grasping Dark", "Хватающая тьма", Dose(slow, 40, 2));
		// Sunlight against the creatures: cast by whoever burns them. Not Void damage, so the Gloom bonus leaves it alone.
		var sunburn = Harm("ME_Sunburn", TargetType.Touch, ActorValue.Health, "Sunburn", "Солнечный ожог", pain, painRussian);
		sunburn.Keywords = new();
		var sunlight = VanillaRecord<IMagicEffectGetter>("DLC1SunDamageFFAimed");
		sunburn.HitShader.SetTo(sunlight.HitShader.FormKey);
		sunburn.HitEffectArt.SetTo(sunlight.HitEffectArt.FormKey);
		Attack("SP_Sunburn", TargetType.Touch, "Sunburn", "Солнечный ожог", Dose(sunburn.FormKey, 10));

		Attack("SP_Stagger", TargetType.Touch, "Last Breath", "Последний вздох", Dose(stagger, 0.5f));
		Attack("SP_Serpent_Shadow", TargetType.Touch, "Grasping Dark", "Хватающая тьма", Dose(damage, 12));
		Attack("SP_Serpent_King", TargetType.Touch, "Grasping Dark", "Хватающая тьма", Dose(damage, 20));
		Attack("SP_CastOut", TargetType.Touch, "Cast Out", "Изгнание", Dose(damage, 10));
		Attack("SP_EmberDrain", TargetType.Touch, "Ember Drain", "Пожирание углей", Dose(damage, 6));
		Attack("SP_EmberDrain_Elder", TargetType.Touch, "Ember Drain", "Пожирание углей", Dose(damage, 12));
		// The DLL puts in the damage that fits the distance, the feedings and the tier.
		Attack("SP_FallenSunBurst", TargetType.Touch, "Fallen Sun", "Павшее солнце", Dose(damage, 80));
		Attack("SP_Collapse", TargetType.Touch, "Collapse", "Схлопывание", Dose(damage, 8));

		BuildLance();
		BuildBreath();

		Signal("EclipseCast", "Eclipse", "Затмение");
		Signal("FallenSunCast", "Fallen Sun", "Павшее солнце");
		Signal("DevourCast", "Devour", "Поглощение");
	}

	static void BuildLance()
	{
		// The bolt of a Dwarven ballista is a spear once it is black.
		var projectile = Copy(mod.Projectiles, VanillaRecord<IProjectileGetter>("TrapDweBallistaBolt06"), "PR_BlackLance");
		projectile.Name = Text("Black Lance", "Чёрное копьё");
		Dress(projectile.Model, Black("LargeBolt01:37"));
		projectile.Flags = 0;
		projectile.Gravity = 0;
		projectile.Speed = 2000;
		projectile.Range = 8000;
		projectile.Explosion.SetToNull();
		projectile.MuzzleFlashModel = "";
		projectile.TextureFilesHashes = null;
		projectile.MuzzleFlashDuration = 0;
		projectile.FadeDuration = 0.5f;
		projectile.ImpactForce = 5;
		projectile.CollisionRadius = 7;
		projectile.RelaunchInterval = 0.25f;

		var effect = Harm("ME_BlackLance", TargetType.Aimed, ActorValue.Health, "Black Lance", "Чёрное копьё",
			"Causes <mag> points of magic damage.", "Наносит <mag> ед. урона магией.");
		effect.Projectile.SetTo(projectile);
		effect.ImpactData.SetTo(Vanilla<IImpactDataSetGetter>("MAGIllusionNegImpactSet"));
		DressHands(effect);
		foreach (var (name, damage) in new[] { ("SP_BlackLance", 45f), ("SP_BlackLance_Queen", 75f) })
		{
			var spell = Attack(name, TargetType.Aimed, "Black Lance", "Чёрное копьё", Dose(effect.FormKey, damage));
			// Her body casts with the right hand only.
			spell.EquipmentType.SetTo(Vanilla<IEquipTypeGetter>("RightHand"));
			spell.BaseCost = 30;
			spell.ChargeTime = 1.3f;
		}
	}

	static void BuildBreath()
	{
		// The shout of Dismay is a dark one already.
		var cone = Copy(mod.Projectiles, VanillaRecord<IProjectileGetter>("VoiceDismayProjectile01"), "PR_LastBreath");
		cone.Name = Text("Last Breath", "Последний вздох");
		cone.Light.SetToNull();
		cone.Speed = 600;
		cone.Range = 600;
		cone.ConeSpread = 20;

		var dismay = VanillaRecord<IMagicEffectGetter>("VoiceDismayingEffect1");
		var effect = Harm("ME_LastBreath", TargetType.Aimed, ActorValue.Health, "Last Breath", "Последний вздох",
			"Causes <mag> points of magic damage.", "Наносит <mag> ед. урона магией.");
		effect.Projectile.SetTo(cone);
		effect.Keywords!.Add(Vanilla<IKeywordGetter>("MagicShout").ToLink<IKeywordGetter>());
		effect.CastingSoundLevel = SoundLevel.VeryLoud;
		if (dismay.Sounds != null)
			effect.Sounds = new ExtendedList<MagicEffectSound>(dismay.Sounds.Select(s => s.DeepCopy()));

		var shout = Add(mod.Shouts, "SH_LastBreath");
		shout.Name = Text("Last Breath", "Последний вздох");
		shout.Description = Text("", "");
		shout.MenuDisplayObject.SetTo(VanillaRecord<IShoutGetter>("UnrelentingForceShoutDraugr").MenuDisplayObject.FormKey);
		// Dragon words: dark, air, fear.
		var words = new[] { ("Vul", "Dark", "Тьма"), ("Su", "Air", "Воздух"), ("Faas", "Fear", "Страх") };
		for (var i = 0; i < words.Length; ++i)
		{
			var word = Add(mod.WordsOfPower, $"WO_LastBreath{i + 1}");
			word.Name = Text(words[i].Item1, words[i].Item1);
			word.Translation = Text(words[i].Item2, words[i].Item3);
			// Whichever word the game picks, the attack is the same.
			var spell = Attack($"SP_LastBreath{i + 1}", TargetType.Aimed, "Last Breath", "Последний вздох", Dose(effect.FormKey, 30));
			spell.Type = SpellType.Voice;
			var part = new ShoutWord { RecoveryTime = 20 };
			part.Word.SetTo(word);
			part.Spell.SetTo(spell);
			shout.WordsOfPower.Add(part);
		}
	}

	// ---- The Gloom bonus

	static void BuildPerk()
	{
		PerkCondition Tab(byte index, params Condition[] conditions)
		{
			var tab = new PerkCondition { RunOnTabIndex = index };
			tab.Conditions.AddRange(conditions);
			return tab;
		}
		PerkCondition TargetInGloom()
		{
			var gloom = new HasMagicEffectKeywordConditionData();
			gloom.Keyword.Link.SetTo(Id("KW_Gloom"));
			return Tab(2, HasNoLight().Prepend(Is(gloom, 1)).ToArray());
		}
		PerkEntryPointModifyValue Bonus(APerkEntryPointEffect.EntryType entry, params PerkCondition[] tabs)
		{
			// Tabs of both entries: the owner, the weapon or spell, the target.
			var bonus = new PerkEntryPointModifyValue { EntryPoint = entry, Modification = PerkEntryPointModifyValue.ModificationType.Multiply, Value = 1.25f, PerkConditionTabCount = 3 };
			bonus.Conditions.AddRange(tabs);
			return bonus;
		}

		var perk = Add(mod.Perks, "PK_Void");
		perk.Name = Text("Hunger of the Void", "Голод Пустоты");
		perk.Description = Text("", "");
		perk.NumRanks = 1;
		perk.Playable = false;
		perk.Hidden = true;
		perk.Effects.Add(Bonus(APerkEntryPointEffect.EntryType.ModAttackDamage, TargetInGloom()));
		var ours = new EPMagic_SpellHasKeywordConditionData();
		ours.Keyword.Link.SetTo(Id("KW_VoidDamage"));
		var magic = Bonus(APerkEntryPointEffect.EntryType.ModSpellMagnitude, Tab(1, Is(ours, 1)), TargetInGloom());
		perk.Effects.Add(magic);
	}

	// ---- Abilities of the races

	static ScriptObjectProperty Property(string name, FormKey form)
	{
		var property = new ScriptObjectProperty { Name = name, Flags = ScriptProperty.Flag.Edited, Alias = -1 };
		property.Object.SetTo(form);
		return property;
	}

	static MagicEffect Trait(string editorId, string english, string russian)
	{
		var trait = Add(mod.MagicEffects, editorId);
		trait.Name = Text(english, russian);
		trait.Description = Text("", "");
		trait.MenuDisplayObject.SetTo(Vanilla<IStaticGetter>("MagicHatMarker"));
		trait.Archetype = new MagicEffectArchetype(Archetype.Script) { ActorValue = ActorValue.None };
		trait.CastType = CastType.ConstantEffect;
		trait.TargetType = TargetType.Self;
		trait.Flags = MagicEffect.Flag.Recover | MagicEffect.Flag.NoArea | MagicEffect.Flag.HideInUI;
		trait.MagicSkill = trait.ResistValue = trait.SecondActorValue = ActorValue.None;
		trait.DualCastScale = 1;
		trait.CastingSoundLevel = SoundLevel.Silent;
		return trait;
	}

	static void BuildAbilities()
	{
		var smoke = Trait("ME_VoidSmoke", "Smoke of the Void", "Дым Пустоты");
		smoke.HitShader.SetTo(Id("EF_VoidSmoke"));
		smoke.Flags |= MagicEffect.Flag.FXPersist;

		// The game's own script for this, used the same way by the Acolyte priests' ability.
		var ash = Trait("ME_BlackAsh", "Black Ash", "Чёрный пепел");
		var script = new ScriptEntry { Name = "magicAttachAshPileOnDeath" };
		script.Properties.Add(Property("AshPileObject", Id("AC_BlackAsh")));
		script.Properties.Add(Property("MagicEffectShader", Id("EF_VoidDeath")));
		script.Properties.Add(new ScriptFloatProperty { Name = "fDelay", Data = 1.25f, Flags = ScriptProperty.Flag.Edited });
		// The body has to last as long as the pool it turns into (Rules::kPoolTime, 5 s): the pool ends with its caster's model.
		script.Properties.Add(new ScriptFloatProperty { Name = "fDelayEnd", Data = 4.5f, Flags = ScriptProperty.Flag.Edited });
		script.Properties.Add(new ScriptFloatProperty { Name = "ShaderDuration", Data = 3, Flags = ScriptProperty.Flag.Edited });
		ash.VirtualMachineAdapter = new VirtualMachineAdapter { Version = 5, ObjectFormat = 2 };
		ash.VirtualMachineAdapter.Scripts.Add(script);

		Effect Shared(string effect, float magnitude) => Dose(Vanilla<IMagicEffectGetter>(effect), magnitude);
		// The draugr's pale blue eyes. Whoever carries poison gets green ones, which only the DLL can draw: no vanilla effect has them.
		var eyes = Shared("AbFXDraugrEyes", 100);
		eyes.Conditions.Add(HasKeyword(Id("KW_Poison"), 0));

		void Ability(string editorId, string english, string russian, params Effect[] effects)
		{
			var ability = Attack(editorId, TargetType.Self, english, russian, effects);
			ability.Type = SpellType.Ability;
			ability.CastType = CastType.ConstantEffect;
		}
		Ability("AB_Husk", "Void Husk", "Оболочка Пустоты", Shared("AbResistFrost", 50), Shared("AbResistPoison", 100), Shared("AbResistDisease", 100),
			Shared("AbWeaknessFireConstant", 25), Shared("AbWaterbreathing", 0), eyes, Dose(smoke.FormKey, 0), Dose(ash.FormKey, 0));
		Ability("AB_Maiden", "Void Maiden", "Дева Пустоты", Shared("AbResistFrost", 50), Shared("AbResistPoison", 100), Shared("AbResistMagic", 15),
			Shared("AbWeaknessFireConstant", 25), Shared("AbWaterwalking", 0), Dose(smoke.FormKey, 0), Dose(ash.FormKey, 0));
		// A Mote implodes: it leaves neither body nor ash.
		Ability("AB_Mote", "Void Mote", "Частица Пустоты", Shared("AbResistPoison", 100), Shared("AbWeaknessFireConstant", 50), Shared("AbWaterwalking", 0),
			Dose(smoke.FormKey, 0));
	}

	// ---- Races and their skins

	static void Skin(string creature, string vanillaAddon, string vanillaSkin, Action<ArmorAddon> dress)
	{
		var addon = Copy(mod.ArmorAddons, VanillaRecord<IArmorAddonGetter>(vanillaAddon), "AA_" + creature);
		addon.Race.SetTo(Id(creature + "Race"));
		addon.AdditionalRaces.Clear();
		dress(addon);
		var skin = Copy(mod.Armors, VanillaRecord<IArmorGetter>(vanillaSkin), "SK_" + creature);
		skin.Name = null;
		skin.Race.SetTo(Id(creature + "Race"));
		skin.Armature.Clear();
		skin.Armature.Add(addon.ToLink());
	}

	static Race NewRace(string creature, string source, string english, string russian, params string[] keywords)
	{
		var race = Copy(mod.Races, VanillaRecord<IRaceGetter>(source), creature + "Race");
		race.Name = Text(english, russian);
		race.Description = Text("", "");
		race.ActorEffect!.Clear();
		race.ActorEffect.Add(Id("AB_" + creature).ToLink<ISpellRecordGetter>());
		race.Skin.SetTo(Id("SK_" + creature));
		foreach (var keyword in keywords.Select(Vanilla<IKeywordGetter>).Append(Id("KW_VoidCreature")))
			if (!race.Keywords!.Any(k => k.FormKey == keyword))
				race.Keywords!.Add(keyword.ToLink<IKeywordGetter>());
		var voice = Id("VT_" + creature).ToLink<IVoiceTypeGetter>();
		race.Voices = new GenderedItem<IFormLinkGetter<IVoiceTypeGetter>>(voice, voice);
		race.MaterialType.SetTo(Vanilla<IMaterialTypeGetter>("MaterialGhost"));
		race.Flags |= Race.Flag.DontShowBloodSpray | Race.Flag.DontShowBloodDecal | Race.Flag.DontShowWeaponBlood;
		return race;
	}

	static AttackData Move(Race race, string attack) =>
		race.Attacks.Single(a => string.Equals(a.AttackEvent, attack, StringComparison.OrdinalIgnoreCase)).AttackData!;

	static void BuildRaces()
	{
		Skin("Husk", "NakedDraugrBodyAA", "SkinDraugr", addon =>
		{
			// The replacement in common use has its two halves of the body first, then the rags.
			Dress(addon.WorldModel!.Male, ("TX_Black", "Eye_L"), ("TX_Black", "Eye_R"), ("TX_Black", "Body_Male_Naked"), ("TX_BlackRags", "ArmorWaist01"));
			Dress(addon.WorldModel.Female, Black("FemaleBodyNaked60", "Rags61", "Shape2", "Shape3", "Shape4", "Shape5"));
			addon.FootstepSound.SetTo(Id("FS_Husk"));
		});
		// The other five shapes of this mesh are glowing veils with an effect shader, which no texture set reaches: the DLL hides them.
		Skin("Maiden", "NakedWisp", "SkinWisp", addon => Dress(addon.WorldModel!.Male, ("TX_BlackCloth", "BodyWrapFabric"), ("TX_Black", "WispMeshMain"),
			("TX_Black", "WispMeshArms"), ("TX_BlackCloth", "hoodFabric"), ("TX_BlackCloth", "ArmFabric"), ("TX_BlackCloth", "SkirtFabric01"),
			("TX_BlackCloth", "SkirtFabric02")));
		Skin("Mote", "NakedWitchlight", "SkinWitchlight", addon => Dress(addon.WorldModel!.Male, ("TX_Mote", "Sphere01")));

		var husk = NewRace("Husk", "DraugrRace", "Void Husk", "Оболочка Пустоты", "MagicNoDistintegrate");
		husk.ImpactDataSet.SetTo(Id("IS_HuskBlows"));
		// It keeps the weapon it was given.
		husk.Flags &= ~Race.Flag.CanPickupItems;
		Move(husk, "attackStart1HMPowerChop").Chance = 1;
		Move(husk, "attackStart2HMPowerChop").Chance = 1;

		var maiden = NewRace("Maiden", "WispRace", "Void Maiden", "Дева Пустоты", "ActorTypeUndead", "MagicNoDistintegrate");
		maiden.UnarmedDamage = 20;
		maiden.Regen[BasicStat.Magicka] = 10;
		var push = Move(maiden, "attackStart_TouchPush");
		push.Spell.SetTo(Id("SP_CastOut"));
		// The blow staggers, as in vanilla but harder. In the spell the stagger would get the Gloom bonus.
		push.Stagger = 1;

		var mote = NewRace("Mote", "WitchlightRace", "Void Mote", "Частица Пустоты", "ActorTypeUndead", "MagicNoDistintegrate");
		// The dive hurts through a spell of the DLL's. The vanilla one slows and freezes.
		mote.UnarmedDamage = 1;
		Move(mote, "attackStart_Attack1").Spell.SetToNull();
	}

	// ---- Weapons

	static readonly (string Text, string Russian) WeaponName = ("Weapon of the Void", "Оружие Пустоты");

	/** Hidden from the body, and it does not fall out of a dying hand. */
	static Weapon NewWeapon(string source, string editorId, string[] shapes)
	{
		var weapon = Copy(mod.Weapons, VanillaRecord<IWeaponGetter>(source), editorId);
		weapon.Name = Text(WeaponName.Text, WeaponName.Russian);
		weapon.MajorFlags |= Weapon.MajorFlag.NonPlayable;
		weapon.Data!.Flags |= WeaponData.Flag.CantDrop | WeaponData.Flag.NonPlayable;
		Dress(weapon.Model, Black(shapes));
		return weapon;
	}

	static readonly Dictionary<string, string[]> WeaponShapes = new()
	{
		["DraugrSword"] = new[] { "EdgeBlood", "EdgeBlood01", "1stPersonNordHeroSword:0" },
		["DraugrWarAxe"] = new[] { "EdgeBlood", "EdgeBlood01", "DraugrWarAxe:0" },
		["DraugrGreatsword"] = new[] { "Edgeblood", "Edgeblood01", "DraugrGreatSword:0" },
		["DraugrBattleAxe"] = new[] { "EdgeBlood", "EdgeBlood01", "DragurBattleAxe:0" },
		["DraugrBow"] = new[] { "NordHeroBow:0" },
		["EbonySword"] = new[] { "Scb", "EdgeBlood", "EdgeBlood05", "EbonySword:0" },
		["EbonyWarAxe"] = new[] { "Scb", "EdgeBlood12", "EdgeBlood13", "EbonyWarAxe:0" },
		["EbonyGreatsword"] = new[] { "EdgeBlood10", "EdgeBlood11", "EbonyGreatSword:0", "Shape3" },
		["EbonyBattleaxe"] = new[] { "EdgeBlood01", "EbonyBattleAxe:0", "Shape2" },
		["EbonyBow"] = new[] { "BowMesh:0" },
		["OrcishBow"] = new[] { "OrcishBow:0" },
		["ElvenBow"] = new[] { "ElvenBowSkinned:0" }
	};

	static readonly Dictionary<string, (string Plain, string Honed, string Ebony)> Arsenal = new()
	{
		["Sword"] = ("DraugrSword", "DraugrSwordHoned", "EbonySword"),
		["Axe"] = ("DraugrWarAxe", "DraugrWarAxeHoned", "EbonyWarAxe"),
		["Greatsword"] = ("DraugrGreatsword", "DraugrGreatswordHoned", "EbonyGreatsword"),
		["Battleaxe"] = ("DraugrBattleAxe", "DraugrBattleAxeHoned", "EbonyBattleaxe"),
		["Bow"] = ("DraugrBow", "DraugrBowSupple", "EbonyBow")
	};

	/** What a tier may carry of one kind, with the level from which it does. An entry named twice comes twice as often. */
	static (string Source, short Level)[] Choices(string tier, string kind)
	{
		var (plain, honed, ebony) = Arsenal[kind];
		return tier switch
		{
			"Husk" => new[] { (plain, (short)1), (honed, (short)13) },
			"Shadow" => new[] { (plain, (short)1), (honed, (short)1), (honed, (short)1) },
			"Spectre" when kind == "Bow" => new[] { ("OrcishBow", (short)1), ("ElvenBow", (short)1), (ebony, (short)1) },
			"Spectre" => new[] { (honed, (short)1), (ebony, (short)1) },
			_ => new[] { (ebony, (short)1) }
		};
	}

	/** Cold as strong as the vanilla draugr's weapon of that rank; poison does the same damage over four seconds. */
	static readonly Dictionary<string, (int Rank, float Damage)> Strength = new() { ["Husk"] = (1, 5), ["Shadow"] = (2, 10), ["Spectre"] = (3, 15), ["King"] = (4, 20) };

	static void BuildWeapons()
	{
		var cold = Copy(mod.MagicEffects, VanillaRecord<IMagicEffectGetter>("EnchFrostDamageFFContact"), "ME_ColdBlade");
		cold.Name = Text("Cold of the Void", "Холод Пустоты");
		cold.Description = Text("Target takes <mag> points of frost damage to Health and Stamina.", "Цель получает <mag> ед. урона холодом здоровью и запасу сил.");
		cold.HitShader.SetTo(Id("EF_VoidHit"));
		cold.EnchantShader.SetTo(Id("EF_ColdBlade"));
		// Without the frost that the vanilla effect sprays on whatever it hits.
		cold.Projectile.SetToNull();
		cold.ImpactData.SetToNull();

		var poison = Copy(mod.MagicEffects, cold, "ME_PoisonBlade");
		poison.Name = Text("Venom of the Void", "Яд Пустоты");
		poison.Description = Text("Target takes <mag> points of poison damage per second for <dur> seconds.", "Цель получает <mag> ед. урона ядом в секунду в течение <dur> сек.");
		poison.Archetype = new MagicEffectArchetype(Archetype.ValueModifier) { ActorValue = ActorValue.Health };
		poison.SecondActorValue = ActorValue.None;
		poison.SecondActorValueWeight = 0;
		poison.ResistValue = ActorValue.PoisonResist;
		poison.Keywords!.Clear();
		poison.EnchantShader.SetTo(Id("EF_PoisonBlade"));
		poison.Sounds?.Clear();

		foreach (var (tier, (rank, damage)) in Strength)
		{
			var source = VanillaRecord<IObjectEffectGetter>($"EnchWeaponFrostDamage0{rank}");
			var coldBlade = Copy(mod.ObjectEffects, source, $"EN_{tier}_Cold");
			coldBlade.Name = Text("Cold of the Void", "Холод Пустоты");
			coldBlade.BaseEnchantment.SetToNull();
			var frost = coldBlade.Effects.Single(e => e.BaseEffect.FormKey == Vanilla<IMagicEffectGetter>("EnchFrostDamageFFContact"));
			frost.BaseEffect.SetTo(cold);
			if (frost.Data!.Magnitude != damage)
				throw new Exception($"{source.EditorID} does {frost.Data.Magnitude} damage, not {damage}");

			var venom = Copy(mod.ObjectEffects, source, $"EN_{tier}_Poison");
			venom.Name = Text("Venom of the Void", "Яд Пустоты");
			venom.BaseEnchantment.SetToNull();
			venom.Effects.Clear();
			venom.Effects.Add(Dose(poison.FormKey, damage / 4, 4));
		}

		foreach (var tier in Strength.Keys)
			foreach (var kind in tier == "King" ? new[] { "Greatsword", "Battleaxe" } : Arsenal.Keys.ToArray())
				foreach (var enchantment in Enchantments(tier))
					BuildWeaponList(tier, kind, enchantment);

		foreach (var (name, source, addonSource, shape) in new[] { ("Iron", "ArmorIronShield", "IronShieldAA", "IronShield:0"), ("Ebony", "ArmorEbonyShield", "EbonyShieldAA", "SteelShield:0") })
		{
			var addon = Copy(mod.ArmorAddons, VanillaRecord<IArmorAddonGetter>(addonSource), $"AA_{name}Shield");
			addon.Race.SetTo(Id("HuskRace"));
			addon.AdditionalRaces.Clear();
			Dress(addon.WorldModel!.Male, Black(shape));
			Dress(addon.WorldModel.Female, Black(shape));
			var shield = Copy(mod.Armors, VanillaRecord<IArmorGetter>(source), $"AR_{name}Shield");
			shield.Name = Text("Shield of the Void", "Щит Пустоты");
			shield.MajorFlags |= Armor.MajorFlag.NonPlayable;
			shield.Race.SetTo(Id("HuskRace"));
			Dress(shield.WorldModel!.Male?.Model, Black(shape));
			Dress(shield.WorldModel.Female?.Model, Black(shape));
			shield.Armature.Clear();
			shield.Armature.Add(addon.ToLink());
		}

		foreach (var (name, source, texture, quiver) in new[]
		{
			("Draugr", "DraugrArrow", "TX_BlackArrow", new[] { "Arrow3", "Arrow2", "Arrow1", "Arrow6", "Arrow4", "Arrow5", "ArrowQuiver:0", "Arrow:0" }),
			("Ebony", "EbonyArrow", "TX_Black", new[] { "Arrow4", "Arrow6", "Arrow1", "Arrow5", "Arrow3", "Arrow2", "ArrowQuiver:0", "Arrow:0" })
		})
		{
			var arrow = Copy(mod.Ammunitions, VanillaRecord<IAmmunitionGetter>(source), $"AM_{name}Arrow");
			arrow.Name = Text("Arrow of the Void", "Стрела Пустоты");
			arrow.MajorFlags |= Ammunition.MajorFlag.NonPlayable;
			arrow.Flags |= Ammunition.Flag.NonPlayable;
			Dress(arrow.Model, quiver.Select(shape => (texture, shape)).ToArray());
			var flight = Copy(mod.Projectiles, vanilla.Resolve<IProjectileGetter>(arrow.Projectile.FormKey), $"PR_{name}Arrow");
			// It cannot be pulled out of the wall it stuck in either.
			flight.Flags &= ~Projectile.Flag.CanBePickedUp;
			Dress(flight.Model, (texture, "trailShort"), (texture, "Flow:0"), (texture, name + "ArrowFlight:0"));
			arrow.Projectile.SetTo(flight);
		}
	}

	static string[] Enchantments(string tier) => tier is "Husk" or "Shadow" ? new[] { "", "_Cold", "_Poison" } : new[] { "_Cold", "_Poison" };

	static void BuildWeaponList(string tier, string kind, string enchantment)
	{
		var list = Add(mod.LeveledItems, $"LL_Weapon_{tier}_{kind}{enchantment}");
		list.Flags = LeveledItem.Flag.CalculateFromAllLevelsLessThanOrEqualPlayer;
		list.Entries = new ExtendedList<LeveledItemEntry>();
		foreach (var (source, level) in Choices(tier, kind))
		{
			// Without an enchantment the tiers share their weapons.
			var name = enchantment == "" ? "WE_" + source : $"WE_{tier}_{source}{enchantment}";
			if (!mod.Weapons.ContainsKey(Id(name)))
			{
				var weapon = NewWeapon(source, name, WeaponShapes[source.Replace("Honed", "").Replace("Supple", "")]);
				if (enchantment != "")
				{
					weapon.ObjectEffect.SetTo(Id($"EN_{tier}{enchantment}"));
					weapon.EnchantmentAmount = 1000;
					weapon.Keywords!.Add(Id("KW" + enchantment).ToLink<IKeywordGetter>());
				}
			}
			var entry = new LeveledItemEntry { Data = new LeveledItemEntryData { Level = level, Count = 1 } };
			entry.Data.Reference.SetTo(Id(name));
			list.Entries.Add(entry);
		}
	}

	// ---- The creatures

	/** Levels follow the player between the two ends. The health at both ends comes from docs/DESIGN.md and is checked against what the game will work out. */
	sealed record Tier(string Name, string Creature, string English, string Russian, short MinLevel, short MaxLevel, short HealthOffset, int LowHealth, int HighHealth,
		string Class, bool IsBoss = false, float Height = 1, string? Loot = null);

	static readonly string[] Residents = { "CreatureFaction", "DraugrFaction", "SkeletonFaction", "NecromancerFaction", "WarlockFaction", "VampireFaction", "SpiderFaction", "SkeeverFaction" };

	static void Employ(Npc npc, Tier tier)
	{
		npc.Name = Text(tier.English, tier.Russian);
		npc.ShortName = null;
		npc.VirtualMachineAdapter = null;
		npc.Race.SetTo(Id(tier.Creature + "Race"));
		// The race has the attacks and the skin; a vanilla race here would bring the vanilla ones back.
		npc.AttackRace.SetToNull();
		npc.WornArmor.SetToNull();
		npc.DefaultOutfit.SetToNull();
		npc.Voice.SetTo(Id("VT_" + tier.Creature));
		var sound = new NpcInheritSound();
		sound.InheritsSoundsFrom.SetTo(Id("AT_" + tier.Creature));
		npc.Sound = sound;
		npc.Class.SetTo(tier.Class.StartsWith("CL_") ? Id(tier.Class) : Vanilla<IClassGetter>(tier.Class));
		// A Mote leaves its embers on the ground through the DLL, which knows whether it had fed or was devoured.
		if (tier.Creature == "Mote")
			npc.DeathItem.SetToNull();
		else
			npc.DeathItem.SetTo(Id("LL_Loot_" + (tier.Loot ?? tier.Name)));
		npc.Height = tier.Height;

		var configuration = npc.Configuration;
		configuration.Flags = NpcConfiguration.Flag.AutoCalcStats | NpcConfiguration.Flag.DoesNotBleed |
			// Not "unique" for a boss: that flag is for a record placed once, and a Queen's stands in five places.
			(tier.IsBoss ? 0 : NpcConfiguration.Flag.Respawn);
		configuration.Level = new PcLevelMult { LevelMult = 1 };
		configuration.CalcMinLevel = tier.MinLevel;
		configuration.CalcMaxLevel = tier.MaxLevel;
		configuration.HealthOffset = tier.HealthOffset;
		configuration.TemplateFlags = 0;
		npc.Template.SetToNull();

		npc.Factions.Clear();
		var factions = Residents.Select(Vanilla<IFactionGetter>).Append(Id("FA_VoidCreatures"));
		foreach (var faction in tier.Creature == "Husk" ? factions : factions.Append(Vanilla<IFactionGetter>("WispFaction")))
		{
			var placement = new RankPlacement();
			placement.Faction.SetTo(faction);
			npc.Factions.Add(placement);
		}
		npc.Keywords ??= new();
		npc.Keywords.Add(Id("KW_Tier" + tier.Name).ToLink<IKeywordGetter>());
		npc.Perks ??= new();
		npc.Perks.Clear();
		Teach(npc, Id("PK_Void"));
		npc.Items ??= new();
		npc.ActorEffect ??= new();
		npc.ActorEffect.Clear();

		CheckHealth(npc, tier);
	}

	static void Teach(Npc npc, FormKey perk)
	{
		var placement = new PerkPlacement { Rank = 1 };
		placement.Perk.SetTo(perk);
		npc.Perks!.Add(placement);
	}

	static void Give(Npc npc, FormKey item, int count = 1)
	{
		var entry = new ContainerEntry { Item = new ContainerItem { Count = count } };
		entry.Item.Item.SetTo(item);
		npc.Items!.Add(entry);
	}

	/**
	 * Health of a creature with automatic stats: its race's, its own offset, and for every level after the first 5 (fNPCHealthLevelBonus) and health's share
	 * of 10 points by the weights of its class. The stored health of 1311 of the 1315 vanilla NPCs with fixed levels agrees.
	 */
	static void CheckHealth(Npc npc, Tier tier)
	{
		IClassGetter work = mod.Classes.TryGetValue(npc.Class.FormKey, out var ours) ? ours : vanilla.Resolve<IClassGetter>(npc.Class.FormKey);
		var perLevel = 5 + 10f * work.StatWeights[BasicStat.Health] / work.StatWeights.Values.Sum(w => (int)w);
		int Health(int level) => (int)MathF.Round(mod.Races[npc.Race.FormKey].Starting[BasicStat.Health] + tier.HealthOffset + (level - 1) * perLevel);
		if (Health(tier.MinLevel) != tier.LowHealth || Health(tier.MaxLevel) != tier.HighHealth)
			throw new Exception($"{npc.EditorID}: health {Health(tier.MinLevel)}-{Health(tier.MaxLevel)}, wanted {tier.LowHealth}-{tier.HighHealth}");
		npc.PlayerSkills!.Health = (ushort)Health(tier.MinLevel);
	}

	static void BuildHusks()
	{
		// All of a King's points go into health.
		var king = Copy(mod.Classes, VanillaRecord<IClassGetter>("EncClassDraugrMelee"), "CL_King");
		king.Name = Text("Void King", "Король Пустоты");
		king.StatWeights[BasicStat.Health] = 1;
		king.StatWeights[BasicStat.Magicka] = 0;
		king.StatWeights[BasicStat.Stamina] = 0;

		const string melee = "EncClassDraugrMelee";
		// Damage perk and fighting style of the vanilla draugr of the same rank.
		foreach (var (tier, stamina, perk, style) in new[]
		{
			(new Tier("Husk", "Husk", "Void Husk", "Оболочка Пустоты", 8, 25, 80, 200, 370, melee), 100, "crExtraDamage0112", "csDraugrMeleeLvl2"),
			(new Tier("Shadow", "Husk", "Void Shadow", "Тень Пустоты", 13, 35, 200, 370, 590, melee), 200, "crExtraDamage015", "csDraugrMeleeLvl3"),
			(new Tier("Spectre", "Husk", "Void Spectre", "Призрак Пустоты", 20, 45, 450, 690, 940, melee, Height: 1.05f), 300, "crExtraDamage02", "csDraugrMeleeLvl4"),
			(new Tier("King", "Husk", "Void King", "Король Пустоты", 40, 60, 765, 1400, 1700, "CL_King", true, 1.15f), 600, "crExtraDamage025", "csDraugrMeleeLvl6")
		})
			foreach (var kind in tier.IsBoss ? new[] { "Greatsword", "Battleaxe" } : new[] { "Sword", "Axe", "SwordShield", "Greatsword", "Battleaxe", "Bow" })
				foreach (var enchantment in Enchantments(tier.Name))
					foreach (var ambush in tier.IsBoss ? new[] { "" } : new[] { "", "_Ambush" })
						BuildHusk(tier with { Loot = tier.Name + enchantment, Class = kind == "Bow" ? "EncClassDraugrMissile" : tier.Class }, kind, enchantment, ambush != "", stamina,
							perk, kind == "Bow" ? "csDraugrMissile" : style);
	}

	static void BuildHusk(Tier tier, string kind, string enchantment, bool ambush, int stamina, string perk, string style)
	{
		var npc = Copy(mod.Npcs, VanillaRecord<INpcGetter>("EncDraugr01Template"), $"{tier.Name}_{kind}{enchantment}{(ambush ? "_Ambush" : "")}");
		Employ(npc, tier);
		npc.Configuration.StaminaOffset = (short)stamina;
		npc.CombatStyle.SetTo(Vanilla<ICombatStyleGetter>(style));
		Teach(npc, Vanilla<IPerkGetter>(perk));
		if (enchantment != "")
			npc.Keywords!.Add(Id("KW" + enchantment).ToLink<IKeywordGetter>());
		if (tier.Name is "Spectre" or "King")
			npc.ActorEffect!.Add(Id("SH_LastBreath").ToLink<ISpellRecordGetter>());

		npc.Items!.Clear();
		Give(npc, Id($"LL_Weapon_{tier.Name}_{(kind == "SwordShield" ? "Sword" : kind)}{enchantment}"));
		if (kind == "SwordShield")
			Give(npc, Id(tier.Name == "Spectre" ? "AR_EbonyShield" : "AR_IronShield"));
		if (kind == "Bow")
			Give(npc, Id(tier.Name == "Spectre" ? "AM_EbonyArrow" : "AM_DraugrArrow"), 20);

		if (ambush)
		{
			// Asleep in the ground until the DLL sets Variable01 and its aggression, as the vanilla ambush script does.
			npc.AIData.Aggression = Aggression.Unaggressive;
			npc.Packages.Add(Vanilla<IPackageGetter>("ambushSleepPackage").ToLink<IPackageGetter>());
			npc.Packages.Add(Vanilla<IPackageGetter>("AmbushSandboxEditorLocation512").ToLink<IPackageGetter>());
		}
	}

	static void BuildMaidensAndMotes()
	{
		// She comes close enough to push, but the lance is her weapon.
		var style = Copy(mod.CombatStyles, VanillaRecord<ICombatStyleGetter>("csAtronachFrost"), "CS_Maiden");
		style.EquipmentScoreMultMagic = 3;
		style.EquipmentScoreMultMelee = 0.5f;
		style.EquipmentScoreMultUnarmed = 0.5f;

		// Invisible: her left hand blocks with it. The vanilla one is made for the wispmother's race.
		var ward = Copy(mod.Armors, VanillaRecord<IArmorGetter>("crWispShield"), "AR_MaidenWard");
		ward.Name = Text("Ward of the Void", "Оберег Пустоты");
		ward.Race.SetTo(Id("MaidenRace"));

		const string wizard = "EncClassAlikrWizard";
		foreach (var (tier, lance) in new[]
		{
			(new Tier("Maiden", "Maiden", "Void Maiden", "Дева Пустоты", 15, 30, 300, 476, 611, wizard), "SP_BlackLance"),
			(new Tier("Queen", "Maiden", "Void Queen", "Королева Пустоты", 40, 60, 600, 1001, 1181, wizard, true, 1.1f), "SP_BlackLance_Queen")
		})
		{
			var maiden = Copy(mod.Npcs, VanillaRecord<INpcGetter>("EncWispMother"), tier.Name);
			Employ(maiden, tier);
			maiden.Configuration.MagickaOffset = 600;
			maiden.CombatStyle.SetTo(style);
			maiden.Items!.Clear();
			Give(maiden, ward.FormKey);
			maiden.ActorEffect!.Add(Id(lance).ToLink<ISpellRecordGetter>());
			KeepWandering(maiden);
		}

		foreach (var tier in new[]
		{
			new Tier("Mote", "Mote", "Void Mote", "Частица Пустоты", 5, 15, -30, 60, 160, "EncClassAnimalPredator"),
			new Tier("ElderMote", "Mote", "Elder Mote", "Древняя Частица", 30, 45, -11, 300, 435, wizard, Height: 1.3f)
		})
		{
			var mote = Copy(mod.Npcs, VanillaRecord<INpcGetter>("EncWisp"), tier.Name);
			Employ(mote, tier);
			// Aggressive alone leaves everybody in peace who is no enemy by faction, and the player is none. The radius makes it attack, as with the Maiden.
			mote.AIData.Aggression = Aggression.Aggressive;
			mote.AIData.AggroRadiusBehavior = true;
			mote.AIData.Warn = 0;
			mote.AIData.WarnOrAttack = 1000;
			mote.AIData.Attack = 1000;
			mote.AIData.Responsibility = Responsibility.AnyCrime;
			KeepWandering(mote);
		}
	}

	/** The one vanilla package of the wispmother that needs neither a script nor linked references: she drifts about the place where she was put. */
	static void KeepWandering(Npc npc)
	{
		npc.Packages.Clear();
		npc.Packages.Add(Vanilla<IPackageGetter>("TestWanderPack").ToLink<IPackageGetter>());
	}
}
