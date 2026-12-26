#pragma once

#include "DarkLightAPI.h"

#include <array>
#include <cstdint>
#include <vector>

// The one way from the game's side (main thread) to the drawing side (the thread that renders). The game's side describes everything it wants
// drawn, every frame; the drawing side takes the newest description. Nothing here ages or moves by itself. No game types, for the offline tests.
namespace Terrors::Visuals
{
	enum class Priority : std::uint8_t
	{
		kFallenSun,
		kAttack,       // Serpent, lance, breath, ring
		kWeapon,       // Smoke along an enchanted blade: only from places left over
		kGloom         // Darkness clinging to a target: last
	};

	struct Point
	{
		float x = 0.0f;
		float y = 0.0f;
		float z = 0.0f;
	};

	/** @brief One body of darkness that is not a creature's own. */
	struct Shape
	{
		Priority                                                              priority = Priority::kAttack;
		std::array<DarkLightAPI::Capsule, DarkLightAPI::kMaxCapsulesPerBody>  capsules{};
		std::uint32_t                                                         capsuleCount = 0;
		bool                                                                  solid = false;
		bool                                                                  pure = false;         // Only darkness, see-through: neither a core nor smoke
		float                                                                 reach = 0.0f;
		float                                                                 strength = 0.0f;
		float                                                                 air = 0.0f;           // Before the fade behind walls
		float                                                                 smokeReach = 0.0f;
		float                                                                 smokeDensity = 0.0f;
		std::array<float, 3>                                                  glowColor{};
		float                                                                 glowRadius = 0.0f;
		float                                                                 glowHalo = 0.0f;
		std::array<DarkLightAPI::Glow, DarkLightAPI::kMaxGlowsPerBody>        glows{};
		bool                                                                  onPlayer = false;     // Follows the stricter limits for the player's screen
	};

	/** @brief What the game's side changes about the body a creature (or the wearer of a ring) already has. */
	struct ActorLook
	{
		std::uint32_t        actor = 0;           // Form ID of the reference
		float                reachScale = 1.0f;   // Eclipse, the breath's inhale
		float                strengthScale = 1.0f;
		float                sizeScale = 1.0f;    // 0 to 1 while it folds up in death; above 1 for a fed Mote
		std::uint32_t        feedings = 0;        // 0 to 3: a Mote's tendrils and ember
		float                emberFlare = 0.0f;   // 0 to 1: before a Collapse
		float                burnt = 0.0f;        // 0 to 1: how much of a Husk's darkness sunlight has taken
		bool                 isPool = false;      // Its place shows a pool at poolCenter instead of its body (Rise, Black Passage, death)
		Point                poolCenter{};
		float                poolSize = 0.0f;     // 0 to 1
		bool                 undrawn = false;     // Gives its place up (dead and gone)
		bool                 hasTether = false;   // Devour: spare capsules reach from a Mote to tetherEnd
		Point                tetherEnd{};
	};

	struct Frame
	{
		std::vector<Shape>     shapes;
		std::vector<ActorLook> looks;
		std::uint32_t          ringWearer = 0;     // The player while wearing one of the two rings: gets a shroud, and everything of ours dims less
		bool                   lanternLit = false; // The player holds the Snuffed Lantern
		Point                  lantern{};
		float                  night = 0.0f;       // 0 to 1: how far a fight against Husks has turned day into night
		bool                   isInside = false;
		bool                   hasLight = false;   // The player carries a light that holds the night off
		float                  daylight = 1.0f;    // Outside: 0 at night, when little light is left to take
	};

	/** @brief Main thread, once a frame. Replaces the last description. */
	void Publish(Frame a_frame);
	/** @brief Rendering thread. */
	Frame Take();
	/** @brief On load, new game and when the game's side stops: nothing is left to draw. */
	void Clear();
}
