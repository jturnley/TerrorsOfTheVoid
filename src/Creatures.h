#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Hands our creatures, their attacks and the ring wearer's shroud to Dark Light, which draws them, and hides the models they replace.
// Only the three races of TerrorsOfTheVoid.esp are touched.
namespace Terrors::Creatures
{
	/** @brief Joins Dark Light. False when it is missing or off: the creatures keep their black models then. */
	bool Connect();
	bool IsConnected();
	/** @brief False while Dark Light is off or cannot draw, and while the player has turned our drawing off. */
	bool IsDrawing();

	struct Drawn
	{
		std::string   name;
		std::uint16_t level = 0;
	};

	/** @brief The creatures that have a place now, for the menu. */
	std::vector<Drawn> GetDrawn();
}
