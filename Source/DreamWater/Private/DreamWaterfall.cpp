// Port of WateryJS src/plunge.js and src/plunge-kernels.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors. See ThirdParty/WateryJS/LICENSE.

#include "DreamWaterfall.h"

namespace DreamWater::Spillway
{
	constexpr double Gravity = 9.81;

	static double Saturate(double X)
	{
		return FMath::Clamp(X, 0.0, 1.0);
	}

	static double Ramp(double A, double B, double X)
	{
		const double T = Saturate((X - A) / (B - A));
		return T * T * (3.0 - 2.0 * T);
	}

	static double Bell(double X)
	{
		return FMath::Exp(-X * X);
	}
}

FDreamWaterfall::FDreamWaterfall(double InWidth, double InStage, double InLevel, double InRelief,
	EDreamWaterfallFlow InFlow, uint32 Seed)
	: Width(FMath::Max(0.01, InWidth)), Stage(FMath::Max(InLevel + 0.3, InStage)), Level(InLevel),
	  Relief(FMath::Max(0.01, InRelief)), Flow(InFlow)
{
	// Reproduce JS's xorshift32 and its signed conversion into a 256 x 256 float lattice.
	uint32 State = Seed ^ 0x59298u;
	if (!State)
	{
		State = 1;
	}
	Lattice.SetNumUninitialized(256 * 256);
	for (float& Value : Lattice)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		Value = float(int32(State)) / 2147483648.f;
	}
}

double FDreamWaterfall::Noise(double X, double Y) const
{
	const int32 I = FMath::FloorToInt32(X);
	const int32 J = FMath::FloorToInt32(Y);
	const int32 A = I & 255;
	const int32 B = (I + 1) & 255;
	const int32 Lo = (J & 255) * 256;
	const int32 Hi = ((J + 1) & 255) * 256;
	const double U = (X - I) * (X - I) * (3.0 - 2.0 * (X - I));
	const double V = (Y - J) * (Y - J) * (3.0 - 2.0 * (Y - J));
	return FMath::Lerp(FMath::Lerp(double(Lattice[Lo + A]), double(Lattice[Lo + B]), U),
		FMath::Lerp(double(Lattice[Hi + A]), double(Lattice[Hi + B]), U), V);
}

double FDreamWaterfall::Head(double Seconds) const
{
	using namespace DreamWater::Spillway;
	if (Flow == EDreamWaterfallFlow::Cycle)
	{
		const double T = Seconds - 16.0 * FMath::FloorToDouble(Seconds / 16.0);
		return Stage + Relief * (-0.187 + 0.293 * (Ramp(0.42, 1.22, T) - Ramp(2.45, 3.8, T))
			+ 0.187 * (Ramp(4.6, 6.8, T) - Ramp(12.1, 15.2, T)));
	}
	return Stage + Relief * (Flow == EDreamWaterfallFlow::Low ? -0.196 : Flow == EDreamWaterfallFlow::High ? 0.122 : 0.0);
}

FDreamWaterfallLip FDreamWaterfall::LipAt(double Y) const
{
	using namespace DreamWater::Spillway;
	FDreamWaterfallLip Lip;
	const double P = Y / Relief;
	const double Tooth = 0.16 * Bell((P + 0.57) / 0.139) + 0.14 * Bell((P - 0.92) / 0.17);
	Lip.Position.X = Relief * (0.12 * Noise(1.33 * P, 5) + 0.043 * Noise(P * 5.2, 1)
		+ 0.018 * Noise(P * 10.7, 30) - 0.46 * Tooth);
	Lip.Position.Y = Y;
	Lip.Position.Z = Stage + Relief * (-0.205 + 0.074 * Noise(2.28 * P, 23) + 0.053 * Noise(P * 5.6, 11)
		+ 0.038 * Noise(P * 14.1, 31) + Tooth + 0.34 * Ramp(0.67, 1.0, 2.0 * FMath::Abs(Y) / Width));
	Lip.Lateral = 0.096 * Noise(1.65 * P, 7) + 0.031 * Noise(5.1 * P, 2);
	Lip.Ledge = 0.083 * Noise(3.13 * P, 13) + 0.043 * Noise(8.6 * P, 55);
	return Lip;
}

FDreamWaterfallRelease FDreamWaterfall::Release(const FDreamWaterfallLip& Lip, double Seconds) const
{
	using namespace DreamWater::Spillway;
	const double Y = Lip.Position.Y;
	const double A = Noise(2.3 * Y + 0.24 * Seconds, 1.78 * Seconds + 4.2);
	const double B = Noise(6.41 * Y - 0.56 * Seconds, 3.3 * Seconds - 2.0);
	const double C = Noise(14.86 * Y + 0.8 * Seconds, 6.17 * Seconds);
	const double Sill = FMath::Max(Level, Lip.Position.Z);
	FDreamWaterfallRelease Source;
	Source.Head = Head(Seconds) + Relief * (0.029 * A + 0.014 * B + 0.005 * C) - Sill;
	const double Depth = 0.71 * FMath::Max(0.0, Source.Head);
	const double U = 1.28 * FMath::Sqrt(Gravity * Depth);
	Source.Position = FVector(Lip.Position.X, Y, Sill + Depth);
	Source.Velocity.X = FMath::Max(0.48, U * (1.0 + Lip.Ledge + 0.075 * B + 0.04 * C));
	Source.Velocity.Y = (Lip.Lateral + 0.061 * A + 0.024 * B) * Ramp(0.0, 0.085, Depth);
	Source.Velocity.Z = -0.145 - 0.122 * U;
	Source.Discharge = Depth * U;
	const double Fall = FMath::Max(0.0, Source.Position.Z - Level);
	const double V = Source.Velocity.Z;
	Source.Duration = (V + FMath::Sqrt(V * V + 2.0 * Gravity * Fall)) / Gravity;
	Source.Energy = Source.Discharge * (Gravity * Fall + 0.5 * (U * U + V * V));
	Source.Churn = 0.45 * A + 0.37 * B + 0.18 * C;
	return Source;
}

FDreamWaterfallSample FDreamWaterfall::Flight(const FDreamWaterfallRelease& Source, double Age)
{
	using namespace DreamWater::Spillway;
	FDreamWaterfallSample P;
	P.Age = Age;
	P.Discharge = Source.Discharge;
	P.Energy = Source.Energy;
	P.Position = Source.Position + Source.Velocity * Age;
	P.Position.Z -= 0.5 * Gravity * Age * Age;
	P.Velocity = Source.Velocity;
	P.Velocity.Z -= Gravity * Age;
	P.Thickness = Source.Discharge / FMath::Max(1.e-9, P.Velocity.Size());
	P.WetMargin = P.Thickness;
	P.Coverage = P.Discharge > 0.0 ? 1.0 : 0.0;
	return P;
}

FDreamWaterfallSample FDreamWaterfall::Impact(const FDreamWaterfallLip& Lip, double Seconds) const
{
	// The arriving packet left the lip before the current frame. Iterate that release
	// time so the pool and the final row of the sheet sample the same moving discharge.
	double Age = FMath::Sqrt(2.0 * (Stage - Level) / DreamWater::Spillway::Gravity);
	FDreamWaterfallRelease Source;
	for (int32 I = 0; I < 4; ++I)
	{
		Source = Release(Lip, Seconds - Age);
		Age = Source.Duration;
	}
	return Flight(Source, Age);
}

FDreamWaterfallSample FDreamWaterfall::Sheet(const FDreamWaterfallLip& Lip, double Seconds, double ArrivalAge, double Fraction) const
{
	using namespace DreamWater::Spillway;
	const double F = Saturate(Fraction);
	const double Age = ArrivalAge * F;
	const double T = Seconds - Age;
	const double Y = Lip.Position.Y;
	const FDreamWaterfallRelease Source = Release(Lip, T);
	FDreamWaterfallSample P = Flight(Source, Age);
	const double Fine = Noise(22.2 * Y + 1.5 * Age, 8.2 * T);
	P.Position.X += 0.013 * F * Fine;
	P.Position.Y += 0.007 * F * Fine;
	P.Position.Z = FMath::Min(P.Position.Z, Head(T) + 0.032);

	// A wet margin below zero tears the sheet. Near the two teeth, individual
	// filaments can outlive their parent stream and drift through those openings.
	const double Remaining = P.Thickness - 0.001 - F * F * (0.0028 + 0.009 * (0.5 + 0.5 * Fine));
	const double End = Width * 0.5 - FMath::Abs(Y);
	const double Hem = End + 0.012 - FMath::Sqrt(F) * (0.03 + 0.2 * Saturate(0.42 +
		0.45 * Noise(0.4 * Y + 31.0, 2.1 * T) + 0.8 * Noise(7.0 * Y, 8.3 * T + 7.0)));
	const double Thread = Ramp(0.46, 0.8, 0.5 + 0.55 * Noise(17.0 * Y, 2.6 * T + 9.0)
		+ 0.35 * Noise(6.3 * Y + 5.0, 1.1 * T));
	const double Drip = Ramp(-0.16, -0.05, Source.Head) * Ramp(0.0, 0.12, F) * (0.27 + 0.6 * Thread) * Ramp(0.25, 0.55, End);
	P.Coverage = FMath::Max(Ramp(0.0, 0.028, Source.Head) * Ramp(-0.008, 0.021, Remaining) * Ramp(0.0, 0.07, Hem), Drip);
	P.WetMargin = FMath::Max(FMath::Min3(Source.Head - 0.003, P.Thickness - 0.0019 * F * F,
		0.05 * (P.Coverage - 0.22)), 0.05 * (Drip - 0.22));
	P.Air = Saturate((0.14 + 0.26 * F + 0.34 * F * F + 0.39 * Source.Churn + 0.18 * Fine
		+ 0.13 * (1.0 - Ramp(0.01, 0.048, P.Thickness))) * Ramp(0.02, 0.36, F));
	return P;
}

FDreamWaterfallSample FDreamWaterfall::Approach(const FDreamWaterfallLip& Lip, double Seconds, double DistanceUpstream) const
{
	using namespace DreamWater::Spillway;
	const double D = FMath::Max(0.0, DistanceUpstream);
	const double X = Lip.Position.X - D;
	const double Y = Lip.Position.Y;
	const double B = Noise(Y * 3.9, (X - Seconds * 1.27) * 3.3);
	const double Upstream = Head(Seconds);
	const double Surface = Upstream + 0.022 * B + 0.016 * Noise(Y * 1.6, X * 1.55 - Seconds * 2.15);
	const FDreamWaterfallRelease Source = Release(Lip, Seconds);
	const double Alpha = Ramp(0.0, 0.62, D);
	FDreamWaterfallSample P = Flight(Source, 0.0);
	P.Position = FVector(X, Y, FMath::Lerp(FMath::Min(Upstream + 0.032, Source.Position.Z), Surface, Alpha));
	P.Velocity = FMath::Lerp(Source.Velocity, FVector(1.27, 0, 0), Alpha);
	P.Air = Saturate((0.075 + 0.13 * B) * Ramp(0.84, 0.08, D));
	P.WetMargin = FMath::Lerp(Source.Head, 0.12, Ramp(0.0, 0.65, D));
	P.Coverage = Ramp(0.0, 0.028, P.WetMargin);
	return P;
}
