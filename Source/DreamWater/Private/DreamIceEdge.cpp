// Edge response adapted from WateryJS src/ice/fracture.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors.
// See ThirdParty/WateryJS/LICENSE in DreamDynamicWorld.

#include "DreamIceEdge.h"

#include <cmath>
#include <limits>

FDreamIceEdgeResponse FDreamIceEdge::Evaluate(double TimeSeconds) const
{
	constexpr double Never = std::numeric_limits<double>::infinity();
	const double Thickness = FMath::Max(0., ThicknessMm * .001);
	const double Ratio = FMath::Max(0., Force) * FMath::Square(.016 / FMath::Max(.004, Thickness));
	auto Ramp = [](double A, double B, double T)
	{
		const double U = FMath::Clamp((T - A) / (B - A), 0., 1.);
		return U * U * (3. - 2. * U);
	};
	// Inverting each smoothstep gives the same impact times on a direct seek and a replay.
	auto Crossing = [&](double Threshold)
	{
		if (Ratio < Threshold)
		{
			return Never;
		}
		const double Load = Threshold / Ratio;
		const bool bHeel = Load <= .125;
		const double U = FMath::Clamp(bHeel ? Load / .125 : (Load - .125) / .875, 0., 1.);
		const double Phase = .5 - std::sin(std::asin(1. - 2. * U) / 3.);
		return bHeel ? HeelSeconds + .19 * Phase : ToeSeconds - .085 + .395 * Phase;
	};

	FDreamIceEdgeResponse Out;
	const double Support = .125 * Ramp(HeelSeconds, HeelSeconds + .19, TimeSeconds)
		+ .875 * Ramp(ToeSeconds - .085, ToeSeconds + .31, TimeSeconds);
	Out.Unload = DetachSeconds == Never ? 0. : Ramp(DetachSeconds, DetachSeconds + .46, TimeSeconds);
	Out.Stress = Support * Ratio * (1. - Out.Unload);
	const double Cut = Crossing(.35);
	const double Failure = Crossing(.71);
	Out.SplitSeconds = Cut <= DetachSeconds ? Cut : Never;
	Out.ReleaseSeconds = Failure <= DetachSeconds ? Failure + .106 : Never;
	Out.AgeSeconds = TimeSeconds - Out.SplitSeconds;
	Out.FreeSeconds = TimeSeconds - Out.ReleaseSeconds;
	const double LoadFraction = FMath::Clamp(Out.Stress, 0., 1.);
	Out.BendMetres = LoadFraction * FMath::Min(Thickness * .121, .0022);
	const double Free = Out.FreeSeconds;
	const double Plunge = Ramp(-.02, .52, Free);
	const double Rebound = .009 * Ramp(.28, .65, Free) * std::exp(-4. * FMath::Max(0., Free - .5))
		* std::sin(15. * (FMath::Max(-1., Free) - .37));
	Out.DropMetres = (.067 * Plunge + Rebound) * (1. - Out.Unload);
	Out.PitchRadians = -std::atan((Out.BendMetres + Out.DropMetres) / Out.HingeMetres);
	Out.Pressure = Ramp(-.065, .13, Out.AgeSeconds);
	Out.Opened = Ramp(0., .29, Free);
	Out.WaveSeconds = FMath::Max(-2., Free);
	Out.RiseMetres = .016 * LoadFraction * Ramp(0., .26, Free);
	return Out;
}
