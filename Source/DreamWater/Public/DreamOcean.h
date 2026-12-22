// Open sea adapted from WateryJS src/offshore/spectrum.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors.
// See ThirdParty/WateryJS/LICENSE in DreamDynamicWorld.

#pragma once

#include "CoreMinimal.h"

/**
 * A seeded, directional swell plus a crossing wind sea. Water level is zero.
 * Coordinates and elevations are metres, time is seconds. The primary swell travels towards -X.
 * The constructor supplies time zero. Update once before sampling each new frame.
 * Height can run concurrently on multiple readers between updates, never during an update.
 */
struct DREAMWATER_API FDreamOcean
{
	explicit FDreamOcean(int32 Seed = 6138);

	/** Absolute time, so pause, replay and backwards scrubbing use exactly the same phases. */
	void Update(float Time);

	/** Sample the same vertical displacement for a vertex or a floating object. */
	float Height(float X, float Y) const;

private:
	struct FComplex
	{
		float Re, Im;
	};

	struct FWave
	{
		double Omega;
		FComplex Amplitude;
		int32 Cell;
	};

	// Input is scattered into bit-reversed order on both axes, ready for the inverse FFT.
	TArray<FWave> Waves;
	TArray<FComplex> Twiddles;
	TArray<FComplex> Scratch;
	TArray<float> Tiles;
	TOptional<float> LastTime;

	void Transform(FComplex* Grid) const;
};
