// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Saint. With the Modding and Linking exceptions in EXCEPTIONS.md.
// Dark Light - the interface for other SKSE plugins. Copy this header into your plugin.
//
// A body of darkness is a shape made of capsules that absorbs light: dark inside, smoke streaming from its skin, and the surroundings
// dimmed within its reach. It can have up to two glowing points, and a mesh of the game can be drawn pure black in its place.
//
// Getting it, at kDataLoaded or later:
//     using GetFn = const DarkLightAPI::Interface* (*)(std::uint32_t);
//     HMODULE dll = GetModuleHandleW(L"DarkLight.dll");
//     auto get = dll ? reinterpret_cast<GetFn>(GetProcAddress(dll, "DarkLight_GetInterface")) : nullptr;
//     const auto* darkLight = get ? get(DarkLightAPI::kInterfaceVersion) : nullptr;  // Null: missing, too old, or off this start
//
// Bodies last one frame: add them again in every call of Callbacks::collect. Everything here is called on the thread that renders.
#pragma once

#include <cstdint>

namespace DarkLightAPI
{
	inline constexpr std::uint32_t kInterfaceVersion = 2;
	inline constexpr std::uint32_t kMaxBodies = 8;             // In one frame, from all plugins together; the first ones win
	inline constexpr std::uint32_t kMaxCapsulesPerBody = 12;
	inline constexpr std::uint32_t kMaxGlowsPerBody = 2;

	// Positions are in the game's world, lengths in game units.
	struct Capsule
	{
		float start[3];
		float radius;
		float end[3];
		float reserved;
	};

	struct Glow
	{
		float position[3];
		float brightness;  // 0 turns it off
	};

	struct Body
	{
		const Capsule* capsules;
		std::uint32_t  capsuleCount;
		std::uint32_t  solid;         // 1: a mesh drawn black fills the shape, so only its smoke is added. 2 (Dark Light 1.2): pure darkness, see-through
		                              // and without smoke; smokeReach is how far it spreads and smokeDensity the light it takes per game unit
		float          reach;         // How far the surroundings darken, from the skin
		float          strength;      // Light absorbed at the skin; 1 leaves about a third, high values reach full black
		float          air;           // Share of the darkness in the air around it, 0 to 1. Fade it out while the body is behind a wall
		float          smokeReach;    // How far smoke streams from the skin
		float          smokeDensity;
		float          glowColor[3];
		float          glowRadius;
		float          glowHalo;      // Share of the brightness in the soft light around a glowing point
		Glow           glows[kMaxGlowsPerBody];
	};

	struct FrameInfo
	{
		std::uint32_t size;           // sizeof(FrameInfo) in Dark Light. Read a member only when size covers it
		std::uint32_t canBlacken;     // 1 when BlackenMesh works. It can change while the game runs
		float         eye[3];         // The camera
		float         frameTime;      // Seconds since the last frame, at most 0.1
	};

	struct Callbacks
	{
		// The world is about to be drawn. Add bodies now, and hide what they replace.
		void (*collect)(const FrameInfo* a_frame, void* a_user);
		// Nothing can be drawn from here on (turned off, a loading screen, no usable shaders): show again what was hidden. Comes once, also
		// when a game is loaded; collect follows when drawing goes on.
		void (*stop)(void* a_user);
	};

	struct Interface
	{
		std::uint32_t version;
		// Name for the log. The callbacks must stay valid for the whole game. 1 when registered.
		int (*Register)(const char* a_name, const Callbacks* a_callbacks, void* a_user);
		// Only inside collect. 1 when the body is drawn this frame, 0 when there is no room or a value in it is unusable: hide nothing then.
		int (*AddBody)(const Body* a_body);
		// Only inside collect. Draws a lit mesh (RE::BSGeometry) pure black this frame, reflecting nothing.
		void (*BlackenMesh)(const void* a_geometry);
		// Version 2. Only inside collect. Turns day into night this frame: takes light from the whole picture, the sky included. a_absorption is for
		// red, green and blue; 3 leaves about a twentieth of the light. Of several plugins the strongest wins. Up to a_clearing game units from the
		// camera the night is thin, for somebody who carries a light; 0 for none.
		void (*DimWorld)(const float a_absorption[3], float a_clearing);
	};
}
