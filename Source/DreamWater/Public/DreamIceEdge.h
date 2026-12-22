// Edge response adapted from WateryJS src/ice/fracture.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors.
// See ThirdParty/WateryJS/LICENSE in DreamDynamicWorld.

#pragma once

#include "CoreMinimal.h"

/** Times are absolute seconds or positive infinity when a threshold is never crossed. */
struct DREAMWATER_API FDreamIceEdgeResponse
{
	double Stress = 0.;
	double SplitSeconds = 0.;
	double ReleaseSeconds = 0.;
	double AgeSeconds = 0.;
	double FreeSeconds = 0.;
	double BendMetres = 0.;
	double DropMetres = 0.;
	double Unload = 0.;
	double HingeMetres = .275;
	double PitchRadians = 0.;
	double Pressure = 0.;
	double Opened = 0.;
	double WaveSeconds = 0.;
	double RiseMetres = 0.;
};

/**
 * Time-seekable animation of a weight rolling from heel to toe onto a free ice edge.
 * Force is dimensionless. The response models visual timing only, not load-bearing safety.
 * Use positive infinity for DetachSeconds to hold the load indefinitely.
 */
struct DREAMWATER_API FDreamIceEdge
{
	double ThicknessMm = 16.;
	double Force = 1.;
	double HeelSeconds = .72;
	double ToeSeconds = 1.19;
	double DetachSeconds = 3.08;

	FDreamIceEdgeResponse Evaluate(double TimeSeconds) const;
};
