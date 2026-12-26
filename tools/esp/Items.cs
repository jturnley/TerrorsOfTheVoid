using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;
using Noggog;
using Archetype = Mutagen.Bethesda.Skyrim.MagicEffectArchetype.TypeEnum;

// Loot, the two rings, the player's spells and the lists the creatures drop from. Each record is a copy of the nearest vanilla one.
static partial class Builder
{
	static partial void BuildItems()
	{
		BuildGlobalsAndMessage();
		BuildSharedItemEffects();
		BuildPlayerSpells();
		BuildTomes();
		BuildIngredientsAndSoulGem();
		BuildPoisons();
		BuildLantern();
		BuildStaff();
		BuildVeil();
		BuildRings();
		BuildLootLists();
	}

	// ---- Small helpers

	static FormKey HatMarker => Vanilla<IStaticGetter>("MagicHatMarker");

	static Effect Effect(FormKey baseEffect, float magnitude = 0, int duration = 0, int area = 0)
	{
		var effect = new Effect { Data = new EffectData { Magnitude = magnitude, Duration = duration, Area = area } };
		effect.BaseEffect.SetTo(baseEffect);
		return effect;
	}

	static void SetEffects(ExtendedList<Effect> list, params Effect[] effects)
	{
		list.Clear();
		list.AddRange(effects);
	}

	static ExtendedList<IFormLinkGetter<IKeywordGetter>> Keywords(params FormKey[] keywords) => new(keywords.Select(k => k.ToLink<IKeywordGetter>()));

	static FormKey VanillaKeyword(string editorId) => Vanilla<IKeywordGetter>(editorId);

	/** An effect without a look, sound or number of its own. What it does comes from a perk, an image space, or the DLL. */
	static MagicEffect PlainEffect(string editorId, CastType cast, TargetType target, string english, string russian,
		string description = "", string russianDescription = "")
	{
		var effect = Add(mod.MagicEffects, editorId);
		effect.Name = Text(english, russian);
		effect.Description = Text(description, russianDescription);
		effect.MenuDisplayObject.SetTo(HatMarker);
		effect.Archetype = new MagicEffectArchetype(Archetype.Script) { ActorValue = ActorValue.None };
		effect.CastType = cast;
		effect.TargetType = target;
		effect.MagicSkill = ActorValue.None;
		effect.ResistValue = ActorValue.None;
		effect.SecondActorValue = ActorValue.None;
		effect.SpellmakingCastingTime = 0.5f;
		effect.DualCastScale = 1;
		effect.CastingSoundLevel = SoundLevel.Silent;
		effect.Flags = MagicEffect.Flag.Recover | MagicEffect.Flag.NoDuration | MagicEffect.Flag.NoMagnitude | MagicEffect.Flag.NoArea;
		if (description.Length == 0)
			effect.Flags |= MagicEffect.Flag.HideInUI;
		return effect;
	}

	static Spell Ability(string editorId, string english, string russian, params Effect[] effects)
	{
		var spell = Add(mod.Spells, editorId);
		spell.Name = Text(english, russian);
		spell.Description = Text("", "");
		spell.MenuDisplayObject.SetTo(HatMarker);
		spell.EquipmentType.SetTo(Vanilla<IEquipTypeGetter>("EitherHand"));
		spell.Type = SpellType.Ability;
		spell.CastType = CastType.ConstantEffect;
		spell.TargetType = TargetType.Self;
		spell.Flags = SpellDataFlag.ManualCostCalc;
		SetEffects(spell.Effects, effects);
		return spell;
	}

	static ObjectEffect WornEnchantment(string editorId, string english, string russian, params Effect[] effects)
	{
		var enchantment = Copy(mod.ObjectEffects, VanillaRecord<IObjectEffectGetter>("DA02EnchPoisonCloak"), editorId);
		enchantment.Name = Text(english, russian);
		SetEffects(enchantment.Effects, effects);
		return enchantment;
	}

	/** Paints shapes of a vanilla model black: their place among all geometry of the mesh, from the root down, and their name. */
	static void Blacken(Model model, params (int Index, string Name)[] shapes)
	{
		model.AlternateTextures = new ExtendedList<AlternateTexture>();
		foreach (var (index, name) in shapes)
		{
			var texture = new AlternateTexture { Index = index, Name = name };
			texture.NewTexture.SetTo(Id("TX_Black"));
			model.AlternateTextures.Add(texture);
		}
	}

	// ---- Globals and the message

	static void BuildGlobalsAndMessage()
	{
		foreach (var name in new[] { "GL_ChastityDropped", "GL_WeddingDropped", "GL_VeilDropped" })
		{
			var global = new GlobalShort(ids.GetNextFormKey(Name(name)), SkyrimRelease.SkyrimSE) { EditorID = Name(name), Data = 0 };
			mod.Globals.Add(global);
		}

		// A line in the corner, not a box to click away.
		var message = Copy(mod.Messages, VanillaRecord<IMessageGetter>("FollowerDismissMessageWait"), "MS_RingsRefuse");
		message.Description = Text("The rings will not suffer each other.", "Кольца не потерпят друг друга.");
	}

	// ---- Effects more than one item uses

	static void BuildSharedItemEffects()
	{
		// The Ebony Mail's smoke, without its looping sound.
		var smoke = Copy(mod.EffectShaders, VanillaRecord<IEffectShaderGetter>("DA02ArmorShadow"), "EF_ItemSmoke");
		smoke.AmbientSound.SetToNull();

		var ringSmoke = PlainEffect("ME_RingSmoke", CastType.ConstantEffect, TargetType.Self, "Shroud of Darkness", "Покров тьмы");
		ringSmoke.HitShader.SetTo(smoke);
		ringSmoke.Flags |= MagicEffect.Flag.FXPersist;
		Ability("AB_RingSmoke", "Shroud of Darkness", "Покров тьмы", Effect(ringSmoke.FormKey));

		// The vanilla night vision without its blue tint, its fade and the blur at the edge. It is not animated: the first key holds as long as the effect.
		var sight = Copy(mod.ImageSpaceAdapters, VanillaRecord<IImageSpaceAdapterGetter>("NightEyeImod"), "IM_NightSight");
		foreach (var keys in new[] { sight.TintColor, sight.FadeColor })
			foreach (var key in keys!)
				key.Color = Color.FromArgb(0, 255, 255, 255);
		foreach (var key in sight.RadialBlurStrength!)
			key.Value = 0;

		var night = PlainEffect("ME_NightSight", CastType.ConstantEffect, TargetType.Self, "Sight in the Dark", "Взор во тьме",
			"The dark hides nothing from you.", "Тьма ничего от вас не скрывает.");
		night.ImageSpaceModifier.SetTo(sight);
		Ability("SP_NightSight", "Sight in the Dark", "Взор во тьме", Effect(night.FormKey));
	}

	// ---- The player's spells

	/** Damage on one target, with our keyword for the Gloom bonus. */
	static MagicEffect PlayerHarm(string editorId, TargetType target, string english, string russian, string description, string russianDescription)
	{
		var effect = PlainEffect(editorId, CastType.FireAndForget, target, english, russian, description, russianDescription);
		effect.Archetype = new MagicEffectArchetype(Archetype.ValueModifier) { ActorValue = ActorValue.Health };
		effect.Flags = MagicEffect.Flag.Hostile | MagicEffect.Flag.Detrimental | MagicEffect.Flag.NoArea | MagicEffect.Flag.PowerAffectsMagnitude |
			MagicEffect.Flag.NoDuration | MagicEffect.Flag.NoRecast;
		effect.BaseCost = 1;
		effect.MagicSkill = ActorValue.Destruction;
		effect.ResistValue = ActorValue.ResistMagic;
		effect.SkillUsageMultiplier = 1;
		effect.CastingSoundLevel = SoundLevel.Loud;
		effect.Keywords = Keywords(Id("KW_VoidDamage"));
		return effect;
	}

	/** Hand effects and sounds while the player readies one of our spells. */
	static void DressCasting(MagicEffect effect, ActorValue skill, uint level)
	{
		var hand = VanillaRecord<IMagicEffectGetter>("InvisibillityFFSelf");
		effect.MagicSkill = skill;
		effect.MinimumSkillLevel = level;
		effect.CastingArt.SetTo(hand.CastingArt.FormKey);
		effect.CastingLight.SetToNull();
		effect.CastingSoundLevel = SoundLevel.Loud;
		effect.Sounds = new ExtendedList<MagicEffectSound>(hand.Sounds!.Select(s => s.DeepCopy()));
		effect.SkillUsageMultiplier = 1;
		effect.BaseCost = 1;
	}

	static Spell PlayerSpell(string editorId, string english, string russian, uint cost, float chargeTime, TargetType target, string halfCostPerk,
		params Effect[] effects)
	{
		var spell = Copy(mod.Spells, VanillaRecord<ISpellGetter>("Invisibility"), editorId);
		spell.Name = Text(english, russian);
		spell.BaseCost = cost;
		// Two hands would neither send two serpents nor a stronger one.
		spell.Flags = SpellDataFlag.ManualCostCalc | SpellDataFlag.NoDualCastModification;
		spell.ChargeTime = chargeTime;
		spell.TargetType = target;
		spell.HalfCostPerk.SetTo(Vanilla<IPerkGetter>(halfCostPerk));
		SetEffects(spell.Effects, effects);
		return spell;
	}

	/** What the DLL casts on a target when the serpent reaches it; the slow follows in SP_SerpentSlow, as for the creatures. */
	static void SerpentHit(string editorId, float damage)
	{
		var spell = PlayerSpell(editorId, "Grasping Dark", "Хватающая тьма", 0, 0, TargetType.Touch, "DestructionApprentice25",
			Effect(Id("ME_SerpentDamage_Player"), damage));
		spell.HalfCostPerk.SetToNull();
	}

	static void BuildPlayerSpells()
	{
		PlayerHarm("ME_SerpentDamage_Player", TargetType.Touch, "Grasping Dark", "Хватающая тьма",
			"Causes <mag> points of magic damage.", "Наносит <mag> ед. урона магией.");
		SerpentHit("SP_Serpent_Player", 25);
		SerpentHit("SP_Serpent_Ring", 40);

		var grasp = PlainEffect("ME_GraspingDark", CastType.FireAndForget, TargetType.Self, "Grasping Dark", "Хватающая тьма",
			"Sends a serpent of darkness along the ground. Whoever it reaches takes <25> points of magic damage and is slowed by <40>% for <2> seconds.",
			"Посылает по земле змею из тьмы. Настигнутая цель получает <25> ед. урона магией и замедляется на <40>% на <2> сек.");
		DressCasting(grasp, ActorValue.Destruction, 25);
		PlayerSpell("SP_GraspingDark", "Grasping Dark", "Хватающая тьма", 55, 0.5f, TargetType.Self, "DestructionApprentice25", Effect(grasp.FormKey));

		var lance = PlayerHarm("ME_BlackLance_Player", TargetType.Aimed, "Black Lance", "Чёрное копьё",
			"A spear of darkness that causes <mag> points of magic damage and leaves Gloom on the target.",
			"Копьё из тьмы наносит <mag> ед. урона магией и оставляет на цели Мрак.");
		DressCasting(lance, ActorValue.Destruction, 50);
		lance.Projectile.SetTo(Id("PR_BlackLance"));
		PlayerSpell("SP_BlackLance_Player", "Black Lance", "Чёрное копьё", 145, 1.0f, TargetType.Aimed, "DestructionAdept50", Effect(lance.FormKey, 50));

		var eclipse = PlainEffect("ME_EclipsePlayer", CastType.FireAndForget, TargetType.Self, "Eclipse", "Затмение",
			"Everything around you goes dark for <4> seconds. Enemies nearby lose their light and are covered in Gloom, which drains Magicka and Stamina.",
			"Всё вокруг погружается во тьму на <4> сек. Враги поблизости теряют свой свет, и их окутывает Мрак, вытягивающий магию и запас сил.");
		DressCasting(eclipse, ActorValue.Illusion, 75);
		PlayerSpell("SP_EclipsePlayer", "Eclipse", "Затмение", 300, 1.3f, TargetType.Self, "IllusionExpert75", Effect(eclipse.FormKey));
	}

	static void BuildTomes()
	{
		Tome("BK_GraspingDark", "SpellTomeIceSpike", "SP_GraspingDark", "Grasping Dark", "Хватающая тьма");
		Tome("BK_BlackLance", "SpellTomeFireball", "SP_BlackLance_Player", "Black Lance", "Чёрное копьё");
		Tome("BK_Eclipse", "SpellTomeInvisibility", "SP_EclipsePlayer", "Eclipse", "Затмение");
	}

	// Tomes keep the look of their school, as every tome does, so that they are known for what they are. Price as a vanilla tome of that rank.
	static void Tome(string editorId, string source, string spell, string english, string russian)
	{
		static string Page(string title) => $"<font face='$HandwrittenFont'><font size='40'><p align='center'>\n{title}\n";
		var book = Copy(mod.Books, VanillaRecord<IBookGetter>(source), editorId);
		book.Name = Text("Spell Tome: " + english, "Том заклинаний: " + russian);
		book.BookText = Text(Page(english), Page(russian));
		var teaches = new BookSpell();
		teaches.Spell.SetTo(Id(spell));
		book.Teaches = teaches;
	}

	// ---- Ingredients, soul gem, poisons

	static void BuildIngredientsAndSoulGem()
	{
		// The ash in its bowl; the bowl stays as it is.
		var ash = Copy(mod.Ingredients, VanillaRecord<IIngredientGetter>("DLC2GhoulAsh"), "IN_VoidAsh");
		ash.Name = Text("Void Ash", "Пепел Пустоты");
		Blacken(ash.Model!, (1, "DLC2SpawnAsh:4"));
		ash.Value = 25;
		SetEffects(ash.Effects,
			Effect(Vanilla<IMagicEffectGetter>("AlchDamageMagicka"), 3),
			Effect(Vanilla<IMagicEffectGetter>("AlchResistFrost"), 3, 60),
			Effect(Vanilla<IMagicEffectGetter>("AlchInvisibillity"), 0, 4),
			Effect(Vanilla<IMagicEffectGetter>("AlchFortifySneak"), 4, 60));

		var ember = Copy(mod.Ingredients, VanillaRecord<IIngredientGetter>("FireSalts"), "IN_DeadEmber");
		ember.Name = Text("Dead Ember", "Мёртвый уголёк");
		Blacken(ember.Model!, (0, "FireSaltPile:0"));
		ember.Value = 35;
		SetEffects(ember.Effects,
			Effect(Vanilla<IMagicEffectGetter>("AlchDamageStamina"), 3),
			Effect(Vanilla<IMagicEffectGetter>("AlchDamageMagicka"), 3),
			Effect(Vanilla<IMagicEffectGetter>("AlchResistFire"), 3, 60),
			Effect(Vanilla<IMagicEffectGetter>("AlchFortifyConjuration"), 5, 60));

		// Filled for good, as the vanilla filled gems are: used up when it is spent.
		var living = Copy(mod.SoulGems, VanillaRecord<ISoulGemGetter>("SoulGemCommonFilled"), "SG_LivingEmber");
		living.Name = Text("Living Ember", "Живой уголёк");
		Blacken(living.Model!, (0, "SoulGemCommon:0"));
		living.Value = 200;
	}

	static void BuildPoisons()
	{
		// As strong as the weapon of a Husk of the middle rank. The DLL makes one bottle last three hits.
		var rime = PoisonEffect("ME_BlackRime", false, "Black Rime", "Чёрный иней",
			"Causes <mag> points of frost damage.", "Наносит <mag> ед. урона холодом.");
		rime.Flags |= MagicEffect.Flag.NoDuration;
		rime.Keywords!.Add(VanillaKeyword("MagicDamageFrost").ToLink<IKeywordGetter>());
		rime.ResistValue = ActorValue.ResistFrost;
		// The smoke belongs to the slow, which lasts; an instant effect would leave it hanging.
		rime.HitShader.SetToNull();
		var slow = PoisonEffect("ME_BlackRimeSlow", true, "Black Rime", "Чёрный иней",
			"Slows by <mag>% for <dur> seconds.", "Замедляет на <mag>% на <dur> сек.");
		slow.Keywords!.Add(VanillaKeyword("MagicSlow").ToLink<IKeywordGetter>());
		slow.ResistValue = ActorValue.ResistFrost;
		var venom = PoisonEffect("ME_BlackVenom", false, "Black Venom", "Чёрный яд",
			"Causes <mag> points of poison damage for <dur> seconds.", "Наносит <mag> ед. урона ядом в течение <dur> сек.");
		venom.ResistValue = ActorValue.PoisonResist;

		Poison("AL_BlackRime", "Black Rime", "Чёрный иней", Effect(rime.FormKey, 16), Effect(slow.FormKey, 50, 3));
		Poison("AL_BlackVenom", "Black Venom", "Чёрный яд", Effect(venom.FormKey, 4, 4));
	}

	static MagicEffect PoisonEffect(string editorId, bool slow, string english, string russian, string description, string russianDescription)
	{
		// Poisons are cast on "self": the engine makes the one who was hit the target.
		var effect = PlainEffect(editorId, CastType.FireAndForget, TargetType.Self, english, russian, description, russianDescription);
		// Of slows only the strongest counts, as with every vanilla one: three doses must not root anybody to the spot.
		effect.Archetype = slow ? new MagicEffectPeakValueModArchetype { ActorValue = ActorValue.SpeedMult } : new MagicEffectArchetype(Archetype.ValueModifier) { ActorValue = ActorValue.Health };
		effect.Flags = MagicEffect.Flag.Hostile | MagicEffect.Flag.Detrimental | MagicEffect.Flag.NoArea | MagicEffect.Flag.FXPersist |
			MagicEffect.Flag.PowerAffectsMagnitude | (slow ? MagicEffect.Flag.Recover | MagicEffect.Flag.NoDeathDispel : 0);
		effect.Keywords = Keywords(VanillaKeyword("MagicAlchHarmful"));
		effect.HitShader.SetTo(Id("EF_ItemSmoke"));
		effect.CastingSoundLevel = SoundLevel.Loud;
		effect.BaseCost = 3;
		return effect;
	}

	static void Poison(string editorId, string english, string russian, params Effect[] effects)
	{
		var poison = Copy(mod.Ingestibles, VanillaRecord<IIngestibleGetter>("FrostbiteVenom"), editorId);
		poison.Name = Text(english, russian);
		Blacken(poison.Model!, (0, "FrostbiteVenom01:0"));
		poison.Flags = Ingestible.Flag.Poison | Ingestible.Flag.NoAutoCalc;
		poison.Value = 90;
		SetEffects(poison.Effects, effects);
	}

	// ---- Lantern, staff, veil

	static void BuildLantern()
	{
		// Only the torch has the attachment to the left hand. No light: black, no reach, no flicker. A million seconds is as good as never burning out;
		// the -1 of lights that hang on walls has no vanilla example on one that is carried.
		var lantern = Copy(mod.Lights, VanillaRecord<ILightGetter>("Torch01"), "LI_SnuffedLantern");
		lantern.Name = Text("Snuffed Lantern", "Погасший фонарь");
		Blacken(lantern.Model!, (4, "Torch:0"));
		lantern.Time = 1000000;
		lantern.Radius = 1;
		lantern.Color = Color.FromArgb(0, 0, 0, 0);
		lantern.FadeValue = 0;
		lantern.Flags = Light.Flag.Dynamic | Light.Flag.CanBeCarried;
		lantern.FlickerIntensityAmplitude = 0;
		lantern.FlickerMovementAmplitude = 0;
		lantern.Sound.SetToNull();
		lantern.Value = 250;
		lantern.Weight = 1;

		var perk = NewPerk("PK_Lantern", "Snuffed Lantern", "Погасший фонарь");
		perk.Effects.Add(Multiply(APerkEntryPointEffect.EntryType.ModDetectionLight, 0.75f, 2));
		var hidden = PlainEffect("ME_Lantern", CastType.ConstantEffect, TargetType.Self, "Snuffed Lantern", "Погасший фонарь",
			"Enemies see you <25>% less well.", "Враги видят вас на <25>% хуже.");
		hidden.PerkToApply.SetTo(perk);
		Ability("AB_Lantern", "Snuffed Lantern", "Погасший фонарь", Effect(hidden.FormKey));
	}

	static Perk NewPerk(string editorId, string english, string russian)
	{
		var perk = Add(mod.Perks, editorId);
		perk.Name = Text(english, russian);
		perk.Description = Text("", "");
		perk.NumRanks = 1;
		perk.Hidden = true;
		return perk;
	}

	static PerkEntryPointModifyValue Multiply(APerkEntryPointEffect.EntryType entry, float value, byte conditionTabs) => new()
	{
		EntryPoint = entry,
		Modification = PerkEntryPointModifyValue.ModificationType.Multiply,
		Value = value,
		PerkConditionTabCount = conditionTabs
	};

	static void BuildStaff()
	{
		// Cast on self, so that nothing flies by itself: the DLL starts the sun.
		var sun = PlainEffect("ME_FallenSun", CastType.FireAndForget, TargetType.Self, "Fallen Sun", "Павшее солнце",
			"Releases a black sun that drifts after your enemy and falls in on itself.",
			"Выпускает чёрное солнце, которое плывёт за вашим врагом и схлопывается.");
		sun.MagicSkill = ActorValue.Destruction;
		sun.CastingSoundLevel = SoundLevel.Loud;

		const int charge = 500, cost = 100;
		var enchantment = Copy(mod.ObjectEffects, VanillaRecord<IObjectEffectGetter>("StaffEnchMagelight"), "EN_FallenSun");
		enchantment.Name = Text("Fallen Sun", "Павшее солнце");
		enchantment.TargetType = TargetType.Self;
		enchantment.Flags |= ObjectEffect.Flag.NoAutoCalc;
		enchantment.EnchantmentCost = cost;
		enchantment.EnchantmentAmount = cost;
		enchantment.ChargeTime = 1.0f;
		SetEffects(enchantment.Effects, Effect(sun.FormKey));

		var firstPerson = Copy(mod.Statics, VanillaRecord<IStaticGetter>("1stPersonStaff03"), "FP_FallenSun");
		Blacken(firstPerson.Model!, (0, "1stPersonStaff03:1"));

		var staff = Copy(mod.Weapons, VanillaRecord<IWeaponGetter>("StaffMagelight"), "ST_FallenSun");
		staff.Name = Text("Fallen Sun", "Павшее солнце");
		Blacken(staff.Model!, (0, "Staff03:1"));
		staff.FirstPersonModel.SetTo(firstPerson);
		staff.ObjectEffect.SetTo(enchantment);
		staff.EnchantmentAmount = charge;
		staff.Data!.Skill = Skill.Destruction;
		staff.BasicStats!.Value = 1500;
		staff.Keywords!.Add(VanillaKeyword("MagicDisallowEnchanting").ToLink<IKeywordGetter>());
		// A template would bring back the vanilla staff's look.
		staff.Template.SetToNull();
	}

	static void BuildVeil()
	{
		var hidden = PlainEffect("ME_MaidensVeil", CastType.ConstantEffect, TargetType.Self, "Maiden's Veil", "Вуаль Девы",
			"When your health falls below <30>%, an Eclipse covers you, once every <2> minutes.",
			"Когда ваше здоровье падает ниже <30>%, вас укрывает Затмение, не чаще раза в <2> минуты.");
		var enchantment = WornEnchantment("EN_MaidensVeil", "Maiden's Veil", "Вуаль Девы", Effect(hidden.FormKey));

		// One addon for people, one for Khajiit and Argonians.
		var addons = new List<FormKey>();
		foreach (var (source, name) in new[] { ("MageApprenticeHoodvariant2AA", "AA_MaidensVeil"), ("MageApprenticeHood_ArgKhajVariant2AA", "AA_MaidensVeil_Beast") })
		{
			var addon = Copy(mod.ArmorAddons, VanillaRecord<IArmorAddonGetter>(source), name);
			Blacken(addon.WorldModel!.Male!, (0, "hood"));
			Blacken(addon.WorldModel.Female!, (0, "hood:0"), (1, "hood:1"));
			addons.Add(addon.FormKey);
		}

		var veil = Copy(mod.Armors, VanillaRecord<IArmorGetter>("TemplateClothesRobesMageAdeptHood"), "HD_MaidensVeil");
		veil.Name = Text("Maiden's Veil", "Вуаль Девы");
		Blacken(veil.WorldModel!.Male!.Model!, (0, "hoodGND:0"));
		Blacken(veil.WorldModel.Female!.Model!, (0, "hoodGND:0"), (1, "hoodGND:1"));
		SetArmature(veil, addons);
		veil.ObjectEffect.SetTo(enchantment);
		veil.Keywords!.Add(VanillaKeyword("MagicDisallowEnchanting").ToLink<IKeywordGetter>());
		veil.Value = 1200;
	}

	static void SetArmature(Armor armor, IEnumerable<FormKey> addons)
	{
		armor.Armature.Clear();
		armor.Armature.AddRange(addons.Select(a => a.ToLink<IArmorAddonGetter>()));
	}

	// ---- The two rings

	static void BuildRings()
	{
		var shroud = ("Darkness wraps you, and hides nothing from you.", "Тьма окутывает вас и ничего от вас не скрывает.");

		// Both go through the game's own limits: 700 armor reaches the cap by itself, 100% resistance the cap for magic.
		var armor = Copy(mod.MagicEffects, VanillaRecord<IMagicEffectGetter>("EnchFortifyArmorRatingSelf"), "ME_ChastityArmor");
		armor.Name = Text("Untouched", "Неприкосновенность");
		armor.Description = Text("Increases Armor Rating by <mag> points.", "Повышает класс брони на <mag> ед.");
		var resist = Copy(mod.MagicEffects, VanillaRecord<IMagicEffectGetter>("EnchResistMagicConstantSelf"), "ME_ChastityMagic");
		resist.Name = Text("Unmoved", "Непоколебимость");
		resist.Description = Text("Increases Magic Resistance by <mag>%.", "Повышает сопротивление магии на <mag>%.");
		// The vanilla one glows blue.
		resist.EnchantShader.SetToNull();
		var chastityShroud = PlainEffect("ME_ChastityShroud", CastType.ConstantEffect, TargetType.Self, "Resentful Darkness", "Обиженная тьма",
			shroud.Item1, shroud.Item2);
		var chastity = WornEnchantment("EN_Chastity", "Resentful Chastity", "Обиженное целомудрие",
			Effect(armor.FormKey, 700), Effect(resist.FormKey, 100), Effect(chastityShroud.FormKey));
		Ring("RG_Chastity", "JewelryRingSilverAmethyst", "RingSilverAmethystAA", "Amethyst01:0", "Amethyst", chastity,
			"Resentful Chastity Ring", "Кольцо обиженного целомудрия");

		var perk = NewPerk("PK_Wedding", "Rebuffed Wedding Band", "Отвергнутое обручальное кольцо");
		perk.Effects.Add(Multiply(APerkEntryPointEffect.EntryType.ModAttackDamage, 2, 3));
		var damage = PlainEffect("ME_WeddingDamage", CastType.ConstantEffect, TargetType.Self, "Scorned Strength", "Сила отвергнутого",
			"Weapons do twice the damage.", "Оружие наносит двойной урон.");
		damage.PerkToApply.SetTo(perk);
		// The creatures' own perk: 25% more against a target in Gloom that carries no light.
		var gloom = PlainEffect("ME_WeddingGloom", CastType.ConstantEffect, TargetType.Self, "Scorned Gloom", "Мрак отвергнутого",
			"Hits leave Gloom, and you do <25>% more damage to a target in Gloom. Heavy attacks send Grasping Dark along the ground.",
			"Удары оставляют Мрак, а цели во Мраке получают от вас на <25>% больше урона. Силовые атаки посылают по земле Хватающую тьму.");
		gloom.PerkToApply.SetTo(Id("PK_Void"));
		var weddingShroud = PlainEffect("ME_WeddingShroud", CastType.ConstantEffect, TargetType.Self, "Scorned Darkness", "Тьма отвергнутого",
			shroud.Item1, shroud.Item2);
		var wedding = WornEnchantment("EN_Wedding", "Rebuffed Vows", "Отвергнутые клятвы",
			Effect(damage.FormKey), Effect(gloom.FormKey), Effect(weddingShroud.FormKey));
		Ring("RG_Wedding", "JewelryRingGold", "RingGoldAA", "Gold01:0", "Gold", wedding,
			"Rebuffed Wedding Band", "Отвергнутое обручальное кольцо");
	}

	static void Ring(string editorId, string source, string sourceAddon, string groundShape, string wornShape, ObjectEffect enchantment,
		string english, string russian)
	{
		var addon = Copy(mod.ArmorAddons, VanillaRecord<IArmorAddonGetter>(sourceAddon), "AA_" + editorId["RG_".Length..]);
		foreach (var model in new[] { addon.WorldModel?.Male, addon.WorldModel?.Female, addon.FirstPersonModel?.Male, addon.FirstPersonModel?.Female })
			if (model != null)
				Blacken(model, (0, wornShape));
		// The vanilla gold ring forgets Khajiit vampires.
		var khajiit = Vanilla<IRaceGetter>("KhajiitRaceVampire").ToLink<IRaceGetter>();
		if (!addon.AdditionalRaces.Contains(khajiit))
			addon.AdditionalRaces.Add(khajiit);

		var ring = Copy(mod.Armors, VanillaRecord<IArmorGetter>(source), editorId);
		ring.Name = Text(english, russian);
		foreach (var model in new[] { ring.WorldModel?.Male?.Model, ring.WorldModel?.Female?.Model })
			if (model != null)
				Blacken(model, (0, groundShape));
		SetArmature(ring, new[] { addon.FormKey });
		ring.ObjectEffect.SetTo(enchantment);
		ring.Keywords = Keywords(VanillaKeyword("ArmorJewelry"), VanillaKeyword("VendorItemJewelry"), VanillaKeyword("JewelryExpensive"),
			VanillaKeyword("ClothingRing"), VanillaKeyword("MagicDisallowEnchanting"));
		ring.Value = 5000;
	}

	// ---- What the dead carry

	static LeveledItem List(string editorId, int chance, bool all, params FormKey[] items)
	{
		var list = Add(mod.LeveledItems, editorId);
		list.ChanceNone = new Percent((100 - chance) / 100.0);
		list.Flags = all ? LeveledItem.Flag.UseAll : LeveledItem.Flag.CalculateForEachItemInCount;
		list.Entries = new ExtendedList<LeveledItemEntry>(items.Select(item =>
		{
			var data = new LeveledItemEntryData { Level = 1, Count = 1 };
			data.Reference.SetTo(item);
			return new LeveledItemEntry { Data = data };
		}));
		return list;
	}

	static void BuildLootLists()
	{
		var ash = List("LL_VoidAsh60", 60, false, Id("IN_VoidAsh")).FormKey;
		var rime = List("LL_BlackRime25", 25, false, Id("AL_BlackRime")).FormKey;
		var venom = List("LL_BlackVenom25", 25, false, Id("AL_BlackVenom")).FormKey;
		var lantern = List("LL_SnuffedLantern15", 15, false, Id("LI_SnuffedLantern")).FormKey;
		var tome = List("LL_Tome10", 10, false, Id("BK_GraspingDark"), Id("BK_BlackLance"), Id("BK_Eclipse")).FormKey;

		// Gold and gems as on a draugr, but not its whole death list, which can hold weapons. The two perk lists answer Golden Touch and Imperial Luck.
		static FormKey Loot(string name) => Vanilla<ILeveledItemGetter>(name);
		var perks = new[] { Loot("LootPerkGoldenTouchChange"), Loot("LootImperialLuck") };
		var small = new[] { Loot("DeathItemDraugrGold"), Loot("LootDraugrGems15") };
		var medium = new[] { Loot("LootDraugrGold"), Loot("LootDraugrGems15"), Loot("LItemGemsSmall25") };
		var large = new[] { Loot("LootDraugrGoldBoss01"), Loot("LootDraugrGems100"), Loot("LItemGems75") };

		var husks = new (string Tier, FormKey[] Items)[]
		{
			("Husk", small.Concat(perks).Append(ash).ToArray()),
			("Shadow", small.Concat(perks).Append(Loot("LItemGemsSmall25")).Append(ash).ToArray()),
			("Spectre", medium.Concat(perks).Concat(new[] { ash, lantern, tome }).ToArray()),
			("King", large.Concat(perks).Concat(new[] { ash, lantern, tome }).ToArray())
		};
		foreach (var (tier, items) in husks)
		{
			List($"LL_Loot_{tier}", 100, true, items);
			List($"LL_Loot_{tier}_Cold", 100, true, items.Append(rime).ToArray());
			List($"LL_Loot_{tier}_Poison", 100, true, items.Append(venom).ToArray());
		}

		// A wispmother leaves glow dust and wrappings.
		var wisp = Loot("DeathItemWisp");
		List("LL_Loot_Maiden", 100, true, small.Concat(perks).Concat(new[] { wisp, tome }).ToArray());
		List("LL_Loot_Queen", 100, true, large.Concat(perks).Concat(new[] { wisp, tome, Id("ST_FallenSun") }).ToArray());
	}
}
