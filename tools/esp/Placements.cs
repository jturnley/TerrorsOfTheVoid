using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;
using Noggog;

// Every creature in the world, from placements.json (chosen by find_placements.py). Cells and worldspaces are only containers here: copies of
// the last official version, with nothing of their own changed.
static partial class Builder
{
	const uint PersistentFlag = 0x400;

	static readonly FormKey Tamriel = FormKey.Factory("00003C:Skyrim.esm");
	static readonly FormKey TamrielPersistent = FormKey.Factory("000D74:Skyrim.esm");
	// DLC1GroundAmbush01. By FormKey, because Dragonborn.esm has another one of the same name, which other animations belong to.
	static readonly FormKey GroundAmbush = FormKey.Factory("00825D:Dawnguard.esm");

	static partial void BuildPlacements()
	{
		// First the worldspace itself: a cell last changed by an older master would bring that master's version of it.
		vanilla.ResolveContext<IWorldspace, IWorldspaceGetter>(Tamriel).GetOrAddAsOverride(mod);

		using var file = JsonDocument.Parse(File.ReadAllText(Path.Combine(sourceFolder, "placements.json")));
		foreach (var site in file.RootElement.GetProperty("sites").EnumerateArray())
		{
			var number = 0;
			foreach (var entry in site.GetProperty("refs").EnumerateArray())
			{
				var name = $"REF_{site.GetProperty("site").GetString()}_{++number}";
				var spot = entry.GetProperty("position").EnumerateArray().Select(v => v.GetSingle()).ToArray();
				var yaw = entry.GetProperty("yaw").GetSingle() * MathF.PI / 180;
				var outside = entry.GetProperty("outside").GetBoolean();
				var boss = entry.TryGetProperty("ref", out var bossName) ? bossName.GetString() : null;
				var ambush = entry.TryGetProperty("ambush", out var rises) && rises.GetBoolean();

				Placement Here() => new() { Position = new P3Float(spot[0], spot[1], spot[2]), Rotation = new P3Float(0, 0, yaw) };

				// Kings and Queens keep the name they are looked up by; the others need theirs only for a FormID that stays the same.
				var actor = new PlacedNpc(ids.GetNextFormKey(Name(boss ?? name)), SkyrimRelease.SkyrimSE)
				{
					EditorID = boss == null ? null : Name(boss),
					Placement = Here()
				};
				actor.Base.SetTo(Id(entry.GetProperty("npc").GetString()!));

				var persistent = boss != null || ambush;
				// Outside, everything persistent belongs to the worldspace's own cell, wherever it stands.
				var cell = Container(persistent && outside ? TamrielPersistent : FormKey.Factory(entry.GetProperty("cell").GetString()!));
				if (ambush)
				{
					var ground = new PlacedObject(ids.GetNextFormKey(Name(name + "_Ground")), SkyrimRelease.SkyrimSE) { Placement = Here() };
					ground.Base.SetTo(GroundAmbush);
					ground.MajorRecordFlagsRaw |= (int)PersistentFlag;
					cell.Persistent.Add(ground);
					var link = new LinkedReferences();
					link.Reference.SetTo(ground);
					actor.LinkedReferences.Add(link);
				}
				if (persistent)
				{
					actor.MajorRecordFlagsRaw |= (int)PersistentFlag;
					cell.Persistent.Add(actor);
				}
				else
					cell.Temporary.Add(actor);
			}
		}
	}

	static readonly Dictionary<FormKey, ICell> containers = new();

	static ICell Container(FormKey key)
	{
		if (!containers.TryGetValue(key, out var cell))
		{
			containers[key] = cell = vanilla.ResolveContext<ICell, ICellGetter>(key).GetOrAddAsOverride(mod);
			cell.Persistent.Clear();
			cell.Temporary.Clear();
			cell.NavigationMeshes.Clear();
			cell.Landscape = null;
		}
		return cell;
	}
}
