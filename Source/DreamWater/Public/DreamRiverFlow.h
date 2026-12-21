// Steady reach algorithm adapted from WateryJS src/reach.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors.

#pragma once

#include "CoreMinimal.h"

/** A circular obstruction or one polygonal waterline in local (downstream, right) metres.
 *  Contour uses absolute coordinates and closes implicitly. It takes precedence over the circle.
 */
struct DREAMWATER_API FDreamRiverStone
{
	float S = 0.f;
	float Y = 0.f;
	float Radius = 0.f;
	TArray<FVector2D> Contour;
};

/** Steady transport over a prescribed bed in a single connected reach. No world or renderer dependency. */
struct DREAMWATER_API FDreamRiverFlow
{
	int32 Rows = 0;
	int32 Columns = 0;

	/** Cell-centred lateral samples, indexed by Row * Columns + Column. Velocities in m/s. */
	TArray<float> Along;
	TArray<float> Across;
	/** Remaining depth in metres after obstacles. Dry cells have zero depth and velocity. */
	TArray<float> Depth;
	/** Paired foam ribbons shed in the lee of obstacles, in [0, 1]. */
	TArray<float> Foam;
	/** One value per station, in metres. Advect a repeating pattern with Travel - PatternSpeed * seconds. */
	TArray<float> Travel;
	static constexpr double PatternSpeed = 0.52;

	/** Every section can conduct flow. Zero requested discharge can still be open. */
	bool bOpen = false;

	/**
	 * Bake on the caller's uniform grid with both endpoints included downstream:
	 * S = LengthM * Row / (Rows - 1), Y = WidthM * ((Column + .5) / Columns - .5).
	 * Supply a depth per cell; non-positive samples represent dry land. Resolve the smallest stones
	 * in both directions. Invalid inputs clear the result. A blocked reach preserves depth but stops
	 * all transport, including foam and travel.
	 */
	void Bake(int32 InRows, int32 InColumns, float LengthM, float WidthM, float FlowM3s,
		const TArray<float>& BedDepthM, const TArray<FDreamRiverStone>& Stones);
};
