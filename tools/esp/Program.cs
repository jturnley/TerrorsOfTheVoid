using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Allocators;
using Mutagen.Bethesda.Plugins.Cache;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;
using Mutagen.Bethesda.Strings;
using Noggog;

// Writes TerrorsOfTheVoid.esp, its strings and src/FormIDs.h. The records themselves are in Creatures.cs, Items.cs and Placements.cs, each of which
// implements one of the three partial methods below.
static partial class Builder
{
	/** The game's Data folder, for the records and names of the official masters. */
	static readonly string Data = Environment.GetEnvironmentVariable("SKYRIM_DATA") ?? throw new InvalidOperationException("Set SKYRIM_DATA to Skyrim's Data folder.");
	const string PluginName = "TerrorsOfTheVoid.esp";
	const string Prefix = "TOTV_";

	static readonly string[] MasterNames = { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" };

	// Every language the game ships. English comes first, Russian is ours, the rest get English.
	static readonly Language[] Languages = { Language.English, Language.Russian, Language.French, Language.German, Language.Italian, Language.Spanish,
		Language.Polish, Language.Japanese, Language.Chinese };

	/** The plugin being made. */
	static SkyrimMod mod = null!;
	/** The five official masters, lowest first, and one link cache over all of them: a lookup gives the last official version of a record. */
	static ISkyrimModGetter[] masters = null!;
	static ILinkCache<ISkyrimMod, ISkyrimModGetter> vanilla = null!;
	/** Folder of the generator's sources and inputs (tools/esp). */
	static string sourceFolder = "";

	static FormIDs ids = null!;

	static partial void BuildCreatures();
	static partial void BuildItems();
	static partial void BuildPlacements();

	/** Player-facing text. Other languages show the English one. */
	static TranslatedString Text(string english, string russian)
	{
		var text = new TranslatedString(Language.English, english);
		foreach (var language in Languages)
			text.Set(language, language == Language.Russian ? russian : english);
		return text;
	}

	/** Full EditorID: the prefix may be left out everywhere. */
	static string Name(string editorId) => editorId.StartsWith(Prefix) ? editorId : Prefix + editorId;

	/** FormKey of a record of ours. The record may be made later, or in another file; one that is never made is reported as dangling. */
	static FormKey Id(string editorId) => ids.Reserve(Name(editorId));

	/** FormKey of an official record by EditorID; fails loudly when there is none of that type. */
	static FormKey Vanilla<T>(string editorId) where T : class, IMajorRecordGetter => VanillaRecord<T>(editorId).FormKey;

	static T VanillaRecord<T>(string editorId) where T : class, IMajorRecordGetter =>
		vanilla.TryResolve<T>(editorId, out var record) ? record : throw new Exception($"no vanilla {typeof(T).Name} {editorId}");

	/** A new record of ours: Add(mod.Spells, "SP_Gloom"). */
	static T Add<T>(IGroup<T> group, string editorId) where T : class, IMajorRecord => group.AddNew(Name(editorId));

	/** A copy of an official record under our own EditorID and FormID: Copy(mod.Races, vanillaRace, "HuskRace"). */
	static T Copy<T, TGetter>(IGroup<T> group, TGetter source, string editorId)
		where T : class, IMajorRecordInternal, TGetter
		where TGetter : class, IMajorRecordGetter
	{
		var copy = (T)(IMajorRecordInternal)source.Duplicate(ids.GetNextFormKey(Name(editorId)));
		copy.EditorID = Name(editorId);
		group.Add(copy);
		return copy;
	}

	static int Main(string[] args)
	{
		CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
		if (args.Length < 3)
		{
			Console.WriteLine("usage: <source folder> <output folder> <FormIDs.h>");
			return 2;
		}
		sourceFolder = args[0];
		var output = args[1];
		Directory.CreateDirectory(output);

		masters = MasterNames.Select(name =>
			(ISkyrimModGetter)SkyrimMod.CreateFromBinaryOverlay(new ModPath(Path.Combine(Data, name)), SkyrimRelease.SkyrimSE)).ToArray();
		vanilla = masters.ToImmutableLinkCache<ISkyrimMod, ISkyrimModGetter>();

		mod = new SkyrimMod(ModKey.FromFileName(PluginName), SkyrimRelease.SkyrimSE);
		mod.IsSmallMaster = true;
		mod.UsingLocalization = true;
		mod.ModHeader.Author = "Terrors of the Void";
		mod.ModHeader.Stats.Version = 1.70f;
		// build.sh works on a copy of the list in the output folder and puts it back only after a clean run.
		ids = new FormIDs(mod.ModKey, Path.Combine(output, "formids.txt"));
		mod.SetAllocator(ids);

		BuildCreatures();
		BuildItems();
		BuildPlacements();

		var problems = Check();
		foreach (var problem in problems)
			Console.WriteLine("ERROR " + problem);
		if (problems.Count > 0)
			return 1;

		foreach (var record in mod.EnumerateMajorRecords())
			FillLanguages(record);
		var next = ids.Save();
		mod.ModHeader.Stats.NextFormID = next;

		var path = Path.Combine(output, PluginName);
		// One thread: with more, the numbers of the texts come out differently every time.
		mod.BeginWrite.ToPath(path).WithLoadOrder(masters.Select(m => m.ModKey)).WithDataFolder(new DirectoryPath(Data))
			.WithExtraIncludedMasters(masters.Select(m => m.ModKey)).SingleThread().Write();
		WriteSequence(Path.Combine(output, "Seq", Path.ChangeExtension(PluginName, ".seq")));
		WriteHeader(args[2]);
		Summarize(path);
		return 0;
	}

	static List<string> Check()
	{
		var problems = new List<string>();
		var all = masters.Append(mod).ToImmutableLinkCache<ISkyrimMod, ISkyrimModGetter>();
		foreach (var record in mod.EnumerateMajorRecords())
		{
			foreach (var link in record.EnumerateFormLinks())
			{
				if (link.IsNull)
					continue;
				if (!all.TryResolveIdentifier(link.FormKey, out string? _))
				{
					var name = link.FormKey.ModKey == mod.ModKey ? ids.NameOf(link.FormKey.ID) : link.FormKey.ToString();
					problems.Add($"{record.EditorID ?? record.FormKey.ToString()} points to {name}, which does not exist");
				}
				// Player (000007) and PlayerRef (000014) have no plain record of the linked type to test against.
				else if (link.Type != typeof(IMajorRecordGetter) && link.FormKey.ID is not (0x7 or 0x14) &&
				         !all.TryResolveIdentifier(link.FormKey, link.Type, out string? _))
					problems.Add($"{record.EditorID ?? record.FormKey.ToString()} points to {link.FormKey}, which is no {link.Type.Name}");
			}
			if (record.FormKey.ModKey != mod.ModKey && record is not (ICellGetter or IWorldspaceGetter))
				problems.Add($"{record.FormKey} {record.EditorID} overrides a vanilla record");
			if (record.FormKey.ModKey == mod.ModKey && record.EditorID != null && !Regex.IsMatch(record.EditorID, $"^{Prefix}[A-Za-z0-9_]+$"))
				problems.Add($"{record.EditorID} cannot be a name in FormIDs.h");
			if (record.FormKey.ModKey == mod.ModKey && record.FormKey.ID is < 0x800 or > 0xFFF)
				problems.Add($"{record.EditorID} {record.FormKey} is outside a light plugin's range");
		}
		return problems;
	}

	// Copied records bring only the languages installed here; the game shows LOOKUP FAILED for a string missing from its language's file.
	static void FillLanguages(object? value, int depth = 0)
	{
		if (value == null || depth > 8)
			return;
		if (value is TranslatedString text)
		{
			var english = text.Lookup(Language.English) ?? text.String ?? "";
			// Set even what is there: an empty text that only the vanilla files hold would not be written.
			foreach (var language in Languages)
				text.Set(language, text.Lookup(language) ?? english);
			return;
		}
		var type = value.GetType();
		if (type.IsPrimitive || type.IsEnum || value is string || value is IFormLinkGetter || value is FormKey)
			return;
		if (value is IEnumerable list)
		{
			// Records inside records (a cell's references) are enumerated on their own.
			foreach (var item in list)
			{
				if (item == null || item.GetType().IsPrimitive || item is IMajorRecordGetter)
					break;
				FillLanguages(item, depth + 1);
			}
			return;
		}
		if (type.Namespace?.StartsWith("Mutagen.Bethesda") != true || type.IsValueType)
			return;
		foreach (var property in type.GetProperties(BindingFlags.Public | BindingFlags.Instance))
			if (property.GetIndexParameters().Length == 0 && property.Name != "StaticRegistration" && !property.PropertyType.IsPrimitive &&
			    !typeof(IMajorRecordGetter).IsAssignableFrom(property.PropertyType))
				FillLanguages(property.GetValue(value), depth + 1);
	}

	/** Lines of a quest that runs from the start of the game are only spoken in a game already begun when the quest is listed in this file. */
	static void WriteSequence(string path)
	{
		Directory.CreateDirectory(Path.GetDirectoryName(path)!);
		using var file = new BinaryWriter(File.Create(path));
		foreach (var quest in mod.Quests.Where(q => q.Flags.HasFlag(Quest.Flag.StartGameEnabled)))
			file.Write((uint)(MasterNames.Length << 24) | quest.FormKey.ID);
	}

	static void WriteHeader(string path)
	{
		var text = new StringBuilder();
		text.Append("#pragma once\n\n// Written by tools/esp/build.sh: the records of TerrorsOfTheVoid.esp by EditorID. Do not edit.\nnamespace Terrors::FormIDs\n{\n");
		foreach (var record in mod.EnumerateMajorRecords().Where(r => r.FormKey.ModKey == mod.ModKey && r.EditorID != null).OrderBy(r => r.FormKey.ID))
			text.Append($"\tinline constexpr RE::FormID {record.EditorID![Prefix.Length..]} = 0x{record.FormKey.ID:X3};\n");
		text.Append("}\n");
		File.WriteAllText(path, text.ToString());
	}

	static void Summarize(string path)
	{
		using var written = SkyrimMod.CreateFromBinaryOverlay(new ModPath(path), SkyrimRelease.SkyrimSE);
		var header = written.ModHeader;
		Console.WriteLine($"{PluginName}: flags {header.Flags}, header {header.Stats.Version}, next ID {header.Stats.NextFormID:X}, " +
			$"masters {string.Join(", ", header.MasterReferences.Select(m => m.Master))}");
		foreach (var group in written.EnumerateMajorRecords().GroupBy(r => r.Registration.Name).OrderBy(g => g.Key, StringComparer.Ordinal))
			Console.WriteLine($"  {group.Key,-22} {group.Count(r => r.FormKey.ModKey == mod.ModKey),4} new {group.Count(r => r.FormKey.ModKey != mod.ModKey),4} overrides");
	}

	/** FormIDs that never change: EditorID and ID by line, in the order they were first given out. */
	sealed class FormIDs : IFormKeyAllocator
	{
		readonly ModKey plugin;
		readonly string file;
		readonly Dictionary<string, uint> known = new();
		readonly HashSet<string> used = new();
		uint next = 0x800;

		public FormIDs(ModKey plugin, string file)
		{
			this.plugin = plugin;
			this.file = file;
			if (!File.Exists(file))
				return;
			foreach (var line in File.ReadAllLines(file).Where(l => l.Length > 0))
			{
				var parts = line.Split(' ');
				var id = Convert.ToUInt32(parts[0], 16);
				if (known.ContainsValue(id))
					throw new Exception($"formids.txt gives {parts[0]} twice");
				known.Add(parts[1], id);
				next = Math.Max(next, id + 1);
			}
		}

		public FormKey Reserve(string editorId)
		{
			if (!known.TryGetValue(editorId, out var id))
				known[editorId] = id = next++;
			return new FormKey(plugin, id);
		}

		public FormKey GetNextFormKey(string? editorId)
		{
			if (editorId == null)
				return GetNextFormKey();
			if (!used.Add(editorId))
				throw new Exception($"{editorId} is made twice");
			return Reserve(editorId);
		}

		public FormKey GetNextFormKey() => throw new Exception("every record needs an EditorID, so that its FormID can stay the same");

		public string NameOf(uint id) => known.FirstOrDefault(pair => pair.Value == id).Key ?? id.ToString("X6");

		public uint Save()
		{
			File.WriteAllText(file, string.Concat(known.OrderBy(pair => pair.Value).Select(pair => $"{pair.Value:X3} {pair.Key}\n")));
			return next;
		}
	}
}
