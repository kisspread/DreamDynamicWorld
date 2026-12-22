// Spectrum and integer-bin random phases adapted from WateryJS src/offshore/spectrum.js
// and src/offshore/random.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors.
// See ThirdParty/WateryJS/LICENSE in DreamDynamicWorld.

#include "DreamOcean.h"

#include <cmath>

namespace DreamWater::Ocean
{
	constexpr int32 N = 64;
	constexpr int32 Area = N * N;
	constexpr int32 Pitch = N + 3; // One wrapped sample before, two after, for cubic reconstruction.
	constexpr int32 TileSize = Pitch * Pitch;
	constexpr double Tau = 2.0 * UE_DOUBLE_PI;
	constexpr double Gravity = 9.81;
	constexpr double Depth = 68.0;
	constexpr double Lengths[] = { 88., 21., 5.75 };
	constexpr int32 Bands = UE_ARRAY_COUNT(Lengths);

	// The random pair belongs to a signed wave vector, independently of traversal order.
	static double Hash01(int32 Bin, int32 Seed, uint32 Lane)
	{
		uint32 H = (uint32(Bin) ^ 0x9E3779B9u) * 0x85EBCA6Bu;
		H = (H ^ uint32(Seed) ^ (H >> 13)) * 0xC2B2AE35u;
		H = (H ^ Lane ^ (H >> 16)) * 0x7FEB352Du;
		H = (H ^ (H >> 15)) * 0x846CA68Bu;
		return double(H ^ (H >> 16)) / 4294967296.0;
	}

	struct FLobe
	{
		double SignificantHeight;
		double Peak;
		double X, Y;
		double Spread, Gamma;

		// JONSWAP with asymmetric peak width and directional cos^(2s)(theta/2) density.
		double Density(double W, double U, double V) const
		{
			const double Sigma = W < Peak ? .07 : .09;
			const double Z = (W - Peak) / (Sigma * Peak);
			const double R = std::exp(-.5 * Z * Z);
			const double Cosine = (X * U + Y * V) / std::sqrt(X * X + Y * Y);
			return std::pow(W, -5.) * std::exp(-1.25 * std::pow(Peak / W, 4.))
				* std::pow(Gamma, R) * std::pow(FMath::Max(0., .5 + .5 * Cosine), Spread);
		}
	};

	// Shorter peak periods than the ship study so several crests cross the near field.
	// Each lobe is normalised independently to variance (significant height / 4)^2.
	constexpr FLobe Lobes[] = {
		{ 1.38, Tau / 4.25, -1., -.24, 15., 4.9 },
		{ 1.15, Tau / 2.8, -.8, .72, 5., 3.3 }
	};

	static FORCEINLINE float Cubic(float A, float B, float C, float D, float T)
	{
		return B + .5f * T * (C - A + T * (2.f*A - 5.f*B + 4.f*C - D + T * (3.f*(B-C) + D-A)));
	}

	static FORCEINLINE float Row(const float* P, float T)
	{
		return Cubic(P[0], P[1], P[2], P[3], T);
	}

	static FORCEINLINE float Sample(const float* Tile, float X, float Y)
	{
		const int32 I = FMath::FloorToInt(X);
		const int32 J = FMath::FloorToInt(Y);
		const float U = X - I;
		const float V = Y - J;
		const float* P = Tile + (I & (N - 1)) + (J & (N - 1)) * Pitch;
		return Cubic(Row(P, U), Row(P + Pitch, U), Row(P + 2*Pitch, U), Row(P + 3*Pitch, U), V);
	}
}

FDreamOcean::FDreamOcean(int32 Seed)
{
	using namespace DreamWater::Ocean;
	static_assert((N & (N - 1)) == 0);
	int32 Reverse[N]{};
	for (int32 I = 1; I < N; ++I) Reverse[I] = (Reverse[I >> 1] >> 1) | ((I & 1) * (N >> 1));
	Twiddles.SetNumZeroed(N);
	for (int32 Half = 1; Half < N; Half *= 2)
	{
		for (int32 J = 0; J < Half; ++J)
		{
			const double Angle = UE_DOUBLE_PI * J / Half;
			Twiddles[Half + J] = { float(std::cos(Angle)), float(std::sin(Angle)) };
		}
	}

	struct FBin
	{
		double Re[2], Im[2], Omega;
		int32 Cell;
	};
	TArray<FBin> Bins;
	Bins.Reserve(2 * Area);
	double Energy[2]{};
	double Low = 0.;
	for (int32 Band = 0; Band < Bands; ++Band)
	{
		const double Dk = Tau / Lengths[Band];
		const double High = .84 * Dk * N * .5;
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 I = 0; I < N; ++I)
			{
				const int32 IX = I < N/2 ? I : I - N;
				const int32 IY = J < N/2 ? J : J - N;
				const double Kx = IX * Dk, Ky = IY * Dk;
				const double K = std::sqrt(Kx*Kx + Ky*Ky);
				if (K == 0. || K < Low || K >= High) continue;
				const double F = std::tanh(K * Depth);
				const double W = std::sqrt(Gravity * K * F);
				// Convert S(omega) d(omega) d(theta) to power on this band's Cartesian grid.
				const double Jacobian = Gravity * (F + K*Depth*(1.-F*F)) / (2.*W*K) * Dk*Dk;
				const int32 Key = IX + 512 * IY + Band * 262144;
				FBin& Bin = Bins.AddDefaulted_GetRef();
				Bin.Cell = Band * Area + Reverse[J] * N + Reverse[I];
				Bin.Omega = W + .12*Kx + .025*Ky;
				for (int32 L = 0; L < 2; ++L)
				{
					const double Random = FMath::Max(1.e-14, Hash01(Key, Seed, 2*L));
					const double Power = -.5 * std::log(Random) * Lobes[L].Density(W, Kx/K, Ky/K) * Jacobian;
					const double Amplitude = std::sqrt(Power);
					const double Phase = Tau * Hash01(Key, Seed, 2*L + 1);
					Bin.Re[L] = Amplitude * std::cos(Phase);
					Bin.Im[L] = Amplitude * std::sin(Phase);
					Energy[L] += 2. * Power;
				}
			}
		}
		Low = High;
	}

	const double A = Lobes[0].SignificantHeight / (4. * std::sqrt(Energy[0]));
	const double B = Lobes[1].SignificantHeight / (4. * std::sqrt(Energy[1]));
	Waves.Reserve(Bins.Num());
	for (const FBin& Bin : Bins)
	{
		const FComplex Amplitude{ float(A * Bin.Re[0] + B * Bin.Re[1]), float(A * Bin.Im[0] + B * Bin.Im[1]) };
		Waves.Add(FWave{ Bin.Omega, Amplitude, Bin.Cell });
	}
	Scratch.SetNumUninitialized(Area * Bands);
	Tiles.SetNumUninitialized(TileSize * Bands);
	Update(0.f);
}

// Positive exponent, no 1/N^2: coefficients were normalised as a Fourier series.
// Both axes are already in bit-reversed order. Column butterflies walk contiguous rows.
void FDreamOcean::Transform(FComplex* Grid) const
{
	using namespace DreamWater::Ocean;
	const FComplex* Roots = Twiddles.GetData();
	auto Butterfly = [](FComplex& A, FComplex& B, FComplex Root)
	{
		const float X = B.Re * Root.Re - B.Im * Root.Im;
		const float Y = B.Re * Root.Im + B.Im * Root.Re;
		B = { A.Re - X, A.Im - Y };
		A = { A.Re + X, A.Im + Y };
	};
	for (int32 Half = 1; Half < N; Half *= 2)
	{
		for (int32 Base = 0; Base < Area; Base += 2 * Half)
		{
			for (int32 J = 0; J < Half; ++J)
				Butterfly(Grid[Base + J], Grid[Base + J + Half], Roots[Half + J]);
		}
	}
	for (int32 Half = 1; Half < N; Half *= 2)
	{
		for (int32 Base = 0; Base < N; Base += 2 * Half)
		{
			for (int32 J = 0; J < Half; ++J)
			{
				FComplex* A = Grid + (Base + J) * N;
				FComplex* B = A + Half * N;
				for (int32 I = 0; I < N; ++I) Butterfly(A[I], B[I], Roots[Half + J]);
			}
		}
	}
}

void FDreamOcean::Update(float Time)
{
	using namespace DreamWater::Ocean;
	if (!FMath::IsFinite(Time) || (LastTime.IsSet() && LastTime.GetValue() == Time)) return;
	FComplex* Grid = Scratch.GetData();
	FMemory::Memzero(Grid, Scratch.Num() * sizeof(FComplex));
	for (const FWave& Wave : Waves)
	{
		const double Phase = Wave.Omega * Time;
		const float C = float(std::cos(Phase)), S = float(std::sin(Phase));
		const FComplex V = Wave.Amplitude;
		Grid[Wave.Cell] = { C * V.Re + S * V.Im, C * V.Im - S * V.Re };
	}

	for (int32 Band = 0; Band < Bands; ++Band)
	{
		FComplex* Field = Grid + Area * Band;
		Transform(Field);
		float* Tile = Tiles.GetData() + TileSize * Band;
		// Each travelling wave contributes its conjugate too. For height alone the
		// real part doubled is exactly the Hermitian sum in createOceanReference.
		for (int32 J = 0; J < Pitch; ++J)
		{
			const FComplex* Line = Field + ((J - 1) & (N - 1)) * N;
			for (int32 I = 0; I < Pitch; ++I)
				Tile[J * Pitch + I] = 2.f * Line[(I - 1) & (N - 1)].Re;
		}
	}
	LastTime = Time;
}

float FDreamOcean::Height(float X, float Y) const
{
	using namespace DreamWater::Ocean;
	// Preserve smooth gradients on the dense near mesh without per-vertex trigonometry.
	float H = 0.f;
	for (int32 Band = 0; Band < Bands; ++Band)
	{
		const float Scale = float(N / Lengths[Band]);
		H += Sample(Tiles.GetData() + Band * TileSize, X * Scale, Y * Scale);
	}

	// Keep the normal sea state untouched. Roll rare extremes smoothly towards +/-1.4 m.
	const float Excess = FMath::Abs(H) - 1.15f;
	if (Excess <= 0.f) return H;
	const float Limited = 1.15f + .25f * Excess / (.25f + Excess);
	return H < 0.f ? -Limited : Limited;
}
