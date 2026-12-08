// The Evergarden

#pragma once

#include "CoreMinimal.h"

/**
 * The labyrinth's numbers, in one place (cm). Everything that is built to the grid or measured
 * against the body reads them from here: the metrics gym, the block kit, and later the layout
 * analyser. See the "Labyrinth Pipeline Plan" doc.
 *
 * The grid is the same on all three axes, because every wall is a floor for some orientation.
 *
 * Body numbers here mirror the defaults of the classes that own them (capsule, hands, movement,
 * doorway, crate, rope). Change both together; the gym is where they get tuned.
 */
namespace EgMetrics
{
	// ---- Grid -------------------------------------------------------------------------------

	/** One grid unit (u). Steps, slabs, lips and handle spacing land on it. */
	inline constexpr float Unit = 50.f;

	/** One module (M = 5u): a storey floor to floor, and the size of big kit pieces, on every axis. */
	inline constexpr float Module = 250.f;

	/** Floor slab thickness: a storey's clear headroom is Module - Slab = 200 cm. */
	inline constexpr float Slab = 50.f;

	// ---- Body ---------------------------------------------------------------------------------

	inline constexpr float BodyHeight = 180.f;     // capsule half height 90
	inline constexpr float BodyRadius = 35.f;
	inline constexpr float ShoulderHeight = 145.f; // above the feet
	inline constexpr float ArmLength = 95.f;       // shoulder to grip
	inline constexpr float JumpApex = 108.f;       // JumpZVelocity 460 under 980 cm/s^2: just clears 100 cm

	/** Highest step walked up without hands. Voxel stairs use 1u steps, so this sits just above. */
	inline constexpr float StepHeight = 55.f;

	/** Highest lip a standing hand reaches (feet to grip). */
	inline constexpr float StandingReach = ShoulderHeight + ArmLength; // 240

	/** Highest lip a jumping hand reaches. */
	inline constexpr float JumpReach = StandingReach + JumpApex; // 348

	// ---- Things ---------------------------------------------------------------------------------

	/** Doorway opening: square, so it's the same shape after the 90-degree turn. */
	inline constexpr float DoorwaySize = 200.f;

	inline constexpr float CrateSize = 100.f;
	inline constexpr float RopeLength = 600.f;

	/** Gap between climbing handles (rungs, grille bars). Well under the arm. */
	inline constexpr float RungSpacing = Unit;

	/** Nothing hands or the rope can touch is thinner than this (thin posts make the rope fight). */
	inline constexpr float MinCollisionThickness = 10.f;
}
