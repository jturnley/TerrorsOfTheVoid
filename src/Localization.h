#pragma once

// Every text a player sees has a key and its English wording in the code. Data\SKSE\Plugins\TerrorsOfTheVoid\Translations\TerrorsOfTheVoid_<LANGUAGE>.txt
// (UTF-8, "key<TAB>text" per line) replaces the wording for the game's language (sLanguage:General).
namespace Terrors::L10n
{
	void Load();
	// The pointers stay valid for the whole game.
	const char* T(const char* a_key, const char* a_english);
	// A widget label that keeps its identity in every language.
	const char* L(const char* a_key, const char* a_english);
}
