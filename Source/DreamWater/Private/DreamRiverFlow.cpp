// Port of WateryJS src/reach.js (bakeReach), https://github.com/maxliebscher/WateryJS/blob/3218d93/src/reach.js
// Copyright (c) 2026 Max Liebscher and WateryJS contributors. MIT license.

#include "DreamRiverFlow.h"

#include <cmath>

namespace DreamWater::RiverFlow
{
	static double Smooth(double X)
	{
		const double T = FMath::Clamp(X, 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	// The caller supplies a fixed-width chart and samples every row directly. Dry cells can
	// narrow the channel. Keep station and lateral coordinates in double precision.
	struct FGrid
	{
		TArray<double> S;
		TArray<double> Y;
		double CellWidth;

		FGrid(const FDreamRiverFlow& Field, double Length, double Width)
			: CellWidth(Width / Field.Columns)
		{
			S.SetNumUninitialized(Field.Rows);
			Y.SetNumUninitialized(Field.Columns);
			for (int32 Row = 0; Row < Field.Rows; ++Row)
			{
				S[Row] = Length * (double(Row) / (Field.Rows - 1));
			}
			for (int32 Col = 0; Col < Field.Columns; ++Col)
			{
				Y[Col] = ((Col + 0.5) * (2.0 / Field.Columns) - 1.0) * (0.5 * Width);
			}
		}
	};

	struct FSection
	{
		const TArray<FVector2D>* Polygon = nullptr;
		double S = 0.0;
		double Y = 0.0;
		double HalfS = 0.0;
		double HalfY = 0.0;

		bool Prepare(const FDreamRiverStone& Stone)
		{
			if (Stone.Contour.IsEmpty())
			{
				S = Stone.S;
				Y = Stone.Y;
				HalfS = HalfY = Stone.Radius;
				return FMath::IsFinite(S) && FMath::IsFinite(Y) && FMath::IsFinite(HalfS) && HalfS > 0.0;
			}
			if (Stone.Contour.Num() < 3)
			{
				return false;
			}
			Polygon = &Stone.Contour;
			FVector2D Lo = (*Polygon)[0];
			FVector2D Hi = Lo;
			for (const FVector2D& Point : *Polygon)
			{
				if (!FMath::IsFinite(Point.X) || !FMath::IsFinite(Point.Y))
				{
					return false;
				}
				Lo.X = FMath::Min(Lo.X, Point.X);
				Lo.Y = FMath::Min(Lo.Y, Point.Y);
				Hi.X = FMath::Max(Hi.X, Point.X);
				Hi.Y = FMath::Max(Hi.Y, Point.Y);
			}
			S = (Hi.X + Lo.X) * 0.5;
			Y = (Hi.Y + Lo.Y) * 0.5;
			HalfS = (Hi.X - Lo.X) * 0.5;
			HalfY = (Hi.Y - Lo.Y) * 0.5;
			return HalfS > 0.0 && HalfY > 0.0 && FMath::IsFinite(HalfS) && FMath::IsFinite(HalfY)
				&& FMath::IsFinite(S) && FMath::IsFinite(Y);
		}

		// Nearest segment distance and odd-even crossing. A concavity should admit water.
		double SignedDistance(const FVector2D& P) const
		{
			bool bInside = false;
			double NearestSq = TNumericLimits<double>::Max();
			FVector2D A = Polygon->Last();
			for (const FVector2D& B : *Polygon)
			{
				const FVector2D Edge = B - A;
				const double LengthSq = Edge.SizeSquared();
				const double T = LengthSq > 0.0
					? FMath::Clamp(FVector2D::DotProduct(P - A, Edge) / LengthSq, 0.0, 1.0) : 0.0;
				NearestSq = FMath::Min(NearestSq, (P - A - Edge * T).SizeSquared());
				if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < A.X + Edge.X * (P.Y - A.Y) / Edge.Y)
				{
					bInside = !bInside;
				}
				A = B;
			}
			const double Distance = FMath::Sqrt(NearestSq);
			return bInside ? -Distance : Distance;
		}

		// Reduce wet area at the core and conveyance on the pressure shoulder and in the lee.
		void ApplyResistance(FDreamRiverFlow& Field, const FGrid& Grid) const
		{
			const double WakeLength = FMath::Clamp(7.0 * FMath::Max3(HalfS, HalfY, 0.08), 0.5, 9.0);
			const double EdgeSoft = FMath::Max(Grid.CellWidth * 0.38, 1.e-5);
			const double ShoulderRange = FMath::Max(HalfY * 1.6, 0.08);
			for (int32 Row = 0; Row < Field.Rows; ++Row)
			{
				const double Station = Grid.S[Row];
				const int32 Start = Row * Field.Columns;
				if (!Polygon)
				{
					const double X = (Station - S) / HalfS;
					if (X < -2.7 || X > 9.0)
					{
						continue;
					}
					for (int32 Col = 0; Col < Field.Columns; ++Col)
					{
						const int32 At = Start + Col;
						const double V = (Grid.Y[Col] - Y) / HalfY;
						const double RR = X * X + V * V;
						if (RR < 1.0)
						{
							Field.Depth[At] = 0.f;
						}
						const double Shoulder = 1.0 - Smooth((RR - 1.0) / 5.76);
						const double Lee = X > 0.0 ? 0.89 * (1.0 - Smooth(X / 9.0)) * FMath::Exp(-V * V / (1.0 + 0.08 * X)) : 0.0;
						Field.Along[At] = float(Field.Along[At] * (1.0 - FMath::Max(Shoulder, Lee)));
					}
					continue;
				}
				if (Station < S - HalfS - WakeLength * 0.25 || Station > S + HalfS + WakeLength)
				{
					continue;
				}
				const double DX = FMath::Max(0.0, Station - (S + HalfS));
				const double WakeWidth = HalfY + 0.06 + 0.1 * DX;
				for (int32 Col = 0; Col < Field.Columns; ++Col)
				{
					const double DY = Grid.Y[Col] - Y;
					if (FMath::Abs(DY) > HalfY + ShoulderRange)
					{
						continue;
					}
					const int32 At = Start + Col;
					const double Distance = SignedDistance(FVector2D(Station, Grid.Y[Col]));
					const double Solid = Smooth((EdgeSoft - Distance) / (2.0 * EdgeSoft));
					const double Shoulder = 1.0 - Smooth(FMath::Max(0.0, Distance) / ShoulderRange);
					const double Lee = DX > 0.0 ? 0.88 * (1.0 - Smooth(DX / WakeLength)) * FMath::Exp(-FMath::Square(DY / WakeWidth)) : 0.0;
					Field.Depth[At] = float(Field.Depth[At] * (1.0 - Solid));
					Field.Along[At] = float(Field.Along[At] * (1.0 - FMath::Max3(0.96 * Solid, 0.32 * Shoulder, Lee)));
				}
			}
		}

		// A compact stream function adds two counter-rotating vortices. Carry the lateral
		// perturbation separately until the streamwise speeds have been renormalised.
		void AddWake(FDreamRiverFlow& Field, const FGrid& Grid, TArray<float>& VortexCross) const
		{
			const double TailLength = FMath::Clamp(4.0 * FMath::Max3(HalfS, HalfY, 0.06), 0.35, 3.4);
			const double Width = FMath::Max(HalfY, 0.06);
			const double Amplitude = 0.12 * FDreamRiverFlow::PatternSpeed;
			for (int32 Row = 0; Row < Field.Rows; ++Row)
			{
				const double Downstream = Grid.S[Row] - (S + HalfS);
				if (Downstream < 0.0 || Downstream > 4.0 * TailLength)
				{
					continue;
				}
				const double X = Downstream / TailLength;
				const double R = X / 0.22;
				const double Ramp = Smooth(R);
				const double RampDerivative = R < 1.0 ? 6.0 * R * (1.0 - R) / 0.22 : 0.0;
				const double Decay = FMath::Exp(-X / 1.55);
				const double F = Ramp * Decay;
				const double DF = (RampDerivative - Ramp / 1.55) * Decay;
				const double Spread = HalfY * 0.55 * FMath::Exp(-X / 0.9);
				const double Ribbon = FMath::Max3(Grid.CellWidth * 0.8, FMath::Min(0.24, HalfY * 0.13 + Downstream * 0.018), 0.025);
				const double FoamScale = 0.94 * FMath::Exp(-X / 1.7);
				for (int32 Col = 0; Col < Field.Columns; ++Col)
				{
					const int32 At = Row * Field.Columns + Col;
					const double DY = Grid.Y[Col] - Y;
					const double V = DY / Width;
					if (Field.Depth[At] <= 0.f || FMath::Abs(V) > 3.6)
					{
						continue;
					}
					const double G = FMath::Exp(-0.5 * V * V);
					const double U = Amplitude * F * (1.0 - V * V) * G;
					Field.Along[At] = float(FMath::Max(0.0, Field.Along[At] + U));
					VortexCross[At] = float(VortexCross[At] - Amplitude * (Width / TailLength) * DF * V * G);

					// Distance to the nearer ribbon gives the larger of the two Gaussians.
					const double Side = FMath::Exp(-0.5 * FMath::Square((FMath::Abs(DY) - Spread) / Ribbon));
					const double Center = 0.38 * FMath::Exp(-0.5 * FMath::Square(DY / (1.45 * Ribbon)));
					Field.Foam[At] = FMath::Max(Field.Foam[At], float(FoamScale * FMath::Max(Side, Center)));
				}
			}
		}
	};

	// Split one supplied discharge at every section. Cumulative discharge at cell centres
	// gives the stream function for the lateral velocity, including around split flow.
	static bool DivideDischarge(FDreamRiverFlow& Field, const FGrid& Grid, double Flow)
	{
		TArray<double> Share;
		Share.SetNumUninitialized(Field.Depth.Num());
		double PreviousArea = 0.0;
		double Distance = 0.0;
		for (int32 Row = 0; Row < Field.Rows; ++Row)
		{
			const int32 Start = Row * Field.Columns;
			double Flux = 0.0;
			double Area = 0.0;
			for (int32 At = Start; At < Start + Field.Columns; ++At)
			{
				const double Wet = Field.Depth[At] * Grid.CellWidth;
				Area += Wet;
				const double Part = Wet * Field.Along[At];
				Share[At] = Flux + 0.5 * Part;
				Flux += Part;
			}
			if (!(Flux > 0.0))
			{
				return false;
			}
			const double Scale = Flow / Flux;
			for (int32 At = Start; At < Start + Field.Columns; ++At)
			{
				Field.Along[At] = Field.Depth[At] > 0.f ? float(Field.Along[At] * Scale) : 0.f;
				Share[At] *= Scale;
			}
			if (Row > 0 && Flow > 0.0)
			{
				Distance += Field.PatternSpeed * (Grid.S[Row] - Grid.S[Row - 1]) * (Area + PreviousArea) / (2.0 * Flow);
				Field.Travel[Row] = float(Distance);
			}
			PreviousArea = Area;
		}
		if (Flow == 0.0)
		{
			return true;
		}
		for (int32 Row = 0; Row < Field.Rows; ++Row)
		{
			const int32 A = FMath::Max(0, Row - 1);
			const int32 B = FMath::Min(Field.Rows - 1, Row + 1);
			const double DS = Grid.S[B] - Grid.S[A];
			for (int32 Col = 0; Col < Field.Columns; ++Col)
			{
				const int32 At = Row * Field.Columns + Col;
				const double U = Field.Along[At];
				if (U > 0.0)
				{
					const double Change = (Share[B * Field.Columns + Col] - Share[A * Field.Columns + Col]) / DS;
					Field.Across[At] = float(FMath::Clamp(-Change / Field.Depth[At], -U, U));
				}
			}
		}
		return true;
	}

	static void RestoreDischarge(FDreamRiverFlow& Field, const FGrid& Grid, double Flow, const TArray<float>& VortexCross)
	{
		for (int32 Row = 0; Row < Field.Rows; ++Row)
		{
			const int32 Start = Row * Field.Columns;
			double Flux = 0.0;
			double Area = 0.0;
			for (int32 At = Start; At < Start + Field.Columns; ++At)
			{
				const double Wet = Field.Depth[At] * Grid.CellWidth;
				Area += Wet;
				Flux += Wet * Field.Along[At];
			}
			// In an almost still stream the negative vortex lobe can clip all the wet
			// cells of a narrow row to zero. Re-distribute over the remaining wet area.
			const double Scale = Flux > 0.0 ? Flow / Flux : Flow / Area;
			for (int32 At = Start; At < Start + Field.Columns; ++At)
			{
				if (Field.Depth[At] > 0.f)
				{
					const float U = float(Flux > 0.0 ? Field.Along[At] * Scale : Scale);
					Field.Along[At] = U;
					Field.Across[At] = FMath::Clamp(Field.Across[At] + VortexCross[At], -U, U);
				}
			}
		}
	}
}

void FDreamRiverFlow::Bake(int32 InRows, int32 InColumns, float LengthM, float WidthM, float FlowM3s,
	const TArray<float>& BedDepthM, const TArray<FDreamRiverStone>& Stones)
{
	using namespace DreamWater::RiverFlow;
	if (InRows < 2 || InColumns < 3 || int64(InRows) * InColumns != BedDepthM.Num() ||
		!FMath::IsFinite(LengthM) || LengthM <= 0.f || !FMath::IsFinite(WidthM) || WidthM <= 0.f ||
		!FMath::IsFinite(FlowM3s) || FlowM3s < 0.f)
	{
		*this = FDreamRiverFlow();
		return;
	}

	TArray<FSection> Sections;
	Sections.Reserve(Stones.Num());
	for (const FDreamRiverStone& Stone : Stones)
	{
		if (!Sections.AddDefaulted_GetRef().Prepare(Stone))
		{
			*this = FDreamRiverFlow();
			return;
		}
	}

	Rows = InRows;
	Columns = InColumns;
	const FGrid Grid(*this, LengthM, WidthM);
	const int32 Count = BedDepthM.Num();
	Depth = BedDepthM;
	Along.SetNumUninitialized(Count);
	Across.Init(0.f, Count);
	Foam.Init(0.f, Count);
	Travel.Init(0.f, Rows);

	// Until DivideDischarge, Along holds the resistance-weighted conveyance profile.
	for (int32 Col = 0; Col < Columns; ++Col)
	{
		const double Relative = (Col + 0.5) * (2.0 / Columns) - 1.0;
		const double BankFactor = Smooth((1.0 - FMath::Abs(Relative)) / 0.19);
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const int32 At = Row * Columns + Col;
			if (!FMath::IsFinite(Depth[At]))
			{
				*this = FDreamRiverFlow();
				return;
			}
			Depth[At] = FMath::Max(0.f, Depth[At]);
			const double D = Depth[At];
			Along[At] = float(std::cbrt(D * D) * BankFactor);
		}
	}

	for (const FSection& Section : Sections)
	{
		Section.ApplyResistance(*this, Grid);
	}
	bOpen = DivideDischarge(*this, Grid, FlowM3s);
	if (!bOpen)
	{
		Along.Init(0.f, Count);
		Travel.Init(0.f, Rows);
		return;
	}
	if (FlowM3s == 0.f || Sections.IsEmpty())
	{
		return;
	}

	TArray<float> VortexCross;
	VortexCross.Init(0.f, Count);
	for (const FSection& Section : Sections)
	{
		Section.AddWake(*this, Grid, VortexCross);
	}
	RestoreDischarge(*this, Grid, FlowM3s, VortexCross);
}
