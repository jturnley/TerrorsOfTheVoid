#!/bin/bash
# Builds TerrorsOfTheVoid.esp, its strings, src/FormIDs.h and tools/esp/formids.txt from the C# files here.
#   build.sh                 writes into data/ and src/
#   build.sh <folder>        a trial: everything goes into that folder, the repository stays as it is
# SKYRIM_DATA has to be Skyrim's Data folder, for example D:/Steam/steamapps/common/Skyrim Special Edition/Data.
# There is no .NET SDK here: the compiler of the VS Build Tools and the runtime are enough. Mutagen comes from houseCARL's server.
set -e
: "${SKYRIM_DATA:?Set SKYRIM_DATA to the Data folder of Skyrim}"
export SKYRIM_DATA
HERE=$(cygpath -m "$(cd "$(dirname "$0")" && pwd)")
ROOT=$(cygpath -m "$HERE/../..")
TRIAL=$1
OUT=$(cygpath -m "${TRIAL:-$ROOT/build/esp}")
CSC="${CSC:-/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/MSBuild/Current/Bin/Roslyn/csc.exe}"
LIB=$(cygpath -m "${MUTAGEN:-$HOME/.claude/skills/housecarl/server}")
RUNTIME=$(cygpath -m "$(ls -d "/c/Program Files/dotnet/shared/Microsoft.NETCore.App/10."* | sort -V | tail -1)")

mkdir -p "$OUT/bin" "$OUT/plugin"
{
	for f in "$RUNTIME"/System*.dll "$RUNTIME"/mscorlib.dll "$RUNTIME"/netstandard.dll "$RUNTIME"/Microsoft.CSharp.dll; do
		case "$f" in *Native*) ;; *) echo "-r:\"$f\"" ;; esac
	done
	for n in DynamicData System.Reactive Testably.Abstractions.FileSystem.Interface TestableIO.System.IO.Abstractions \
		TestableIO.System.IO.Abstractions.Wrappers System.IO.Abstractions Mutagen.Bethesda.Core Mutagen.Bethesda.Kernel Mutagen.Bethesda.Skyrim \
		Noggog.CSharpExt Loqui; do
		echo "-r:\"$LIB/$n.dll\""
	done
	# A part that does not exist yet is left out: its partial method then does nothing.
	for n in Program Creatures Items Placements; do
		if [ -f "$HERE/$n.cs" ]; then echo "\"$HERE/$n.cs\""; fi
	done
} > "$OUT/build.rsp"
MSYS_NO_PATHCONV=1 "$CSC" -noconfig -nostdlib+ -nologo -langversion:latest -nullable:enable -out:"$OUT/bin/builder.dll" "@$OUT/build.rsp"
cp -u "$LIB"/*.dll "$OUT/bin/"
echo '{"runtimeOptions":{"tfm":"net10.0","framework":{"name":"Microsoft.NETCore.App","version":"10.0.0"},"configProperties":{"System.Globalization.Invariant":true}}}' \
	> "$OUT/bin/builder.runtimeconfig.json"

if [ -f "$HERE/formids.txt" ]; then cp "$HERE/formids.txt" "$OUT/plugin/formids.txt"; else rm -f "$OUT/plugin/formids.txt"; fi
dotnet "$OUT/bin/builder.dll" "$HERE" "$OUT/plugin" "$OUT/FormIDs.h"

if [ -z "$TRIAL" ]; then
	mkdir -p "$ROOT/data/Strings" "$ROOT/data/Seq"
	cp "$OUT/plugin/TerrorsOfTheVoid.esp" "$ROOT/data/"
	cp "$OUT/plugin/Strings/"TerrorsOfTheVoid_* "$ROOT/data/Strings/"
	cp "$OUT/plugin/Seq/TerrorsOfTheVoid.seq" "$ROOT/data/Seq/"
	cp "$OUT/plugin/formids.txt" "$HERE/formids.txt"
	cmp -s "$OUT/FormIDs.h" "$ROOT/src/FormIDs.h" || cp "$OUT/FormIDs.h" "$ROOT/src/FormIDs.h"
fi
