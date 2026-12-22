// Reference values from WateryJS src/reach.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors.

#include "DreamRiverFlow.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamWater::RiverFlowTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// 12.5 cm cells. Dry margins, raised sill, one round stone and one concave outline.
	static void BakeSurvey(FDreamRiverFlow& Field)
	{
		constexpr int32 Rows = 129;
		constexpr int32 Columns = 49;
		TArray<float> Bed;
		Bed.Reserve(Rows * Columns);
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const float S = Row * 0.125f;
			const float Sill = 0.25f * FMath::Max(0.f, 1.f - FMath::Abs(S - 7.f) * 0.5f);
			for (int32 Col = 0; Col < Columns; ++Col)
			{
				const float Y = (Col - 24) * 0.125f;
				Bed.Add(FMath::Abs(Y) >= 2.875f ? -0.25f : 0.625f - 0.125f * FMath::Abs(Y) - Sill);
			}
		}
		FDreamRiverStone Round;
		Round.S = 3.f;
		Round.Radius = 0.5f;
		FDreamRiverStone Outline;
		Outline.Contour = { FVector2D(9, -0.875), FVector2D(9.75, -1.25), FVector2D(10.5, -0.5),
			FVector2D(10.25, 0.125), FVector2D(9.625, -0.125), FVector2D(9.25, 0.125) };
		Field.Bake(Rows, Columns, 16.f, 6.125f, 1.25f, Bed, { Round, Outline });
	}

	static bool AllZero(const TArray<float>& Values)
	{
		return !Values.ContainsByPredicate([](float Value) { return Value != 0.f; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRiverReferenceTest, "DreamWater.RiverFlow.WateryJS", DreamWater::RiverFlowTests::Flags)
bool FDreamRiverReferenceTest::RunTest(const FString& Parameters)
{
	FDreamRiverFlow Field;
	DreamWater::RiverFlowTests::BakeSurvey(Field);
	if (!TestTrue(TEXT("complete open survey"), Field.bOpen && Field.Rows == 129 && Field.Columns == 49 &&
		Field.Travel.Num() == 129 && Field.Depth.Num() == 6321 && Field.Along.Num() == 6321 &&
		Field.Across.Num() == 6321 && Field.Foam.Num() == 6321))
	{
		return false;
	}

	// Sampled directly from bakeReach with sections at 0 and 16, halfWidth 3.0625,
	// maxStep .125, columns 49, discharge 1.25, default speed and the bed above.
	struct FSample
	{
		int32 Row, Col;
		float U, V, H, Foam, Travel;
	};
	const FSample Samples[] =
	{
		{  0, 24, 0.606667936f,  0.000000000f, 0.625f,     0.f,           0.f },
		{  0, 46, 0.197893098f,  0.000000000f, 0.28125f,   0.f,           0.f },
		{ 18, 20, 0.276821584f, -0.276821584f, 0.5625f,    0.f,           2.365593750f },
		{ 18, 28, 0.276821584f,  0.276821584f, 0.5625f,    0.f,           2.365593750f },
		{ 24, 24, 0.f,           0.f,          0.f,        0.f,           3.064546875f },
		{ 32, 26, 0.308849931f, -0.023212910f, 0.59375f,   0.743886650f,  4.026343750f },
		{ 56, 24, 1.475007296f,  0.f,          0.375f,     0.320291013f,  6.595468750f },
		{ 77, 23, 0.483289331f,  0.420276254f, 0.3046875f, 0.124701172f,  8.641201080f },
		{ 78, 22, 0.f,           0.f,          0.f,        0.f,           8.740860039f },
		{ 84, 20, 0.349861801f,  0.349341691f, 0.28125f,   0.325512379f,  9.382413909f },
		{ 87, 16, 0.282562286f,  0.061405547f, 0.5f,       0.485282272f,  9.775764753f },
		{104, 19, 0.400416464f, -0.018764783f, 0.546875f,  0.466215014f, 12.009936628f },
		{128, 19, 0.573105216f, -0.000255938f, 0.546875f,  0.318938464f, 15.164061628f }
	};
	for (const FSample& Sample : Samples)
	{
		const int32 At = Sample.Row * Field.Columns + Sample.Col;
		const FString Label = FString::Printf(TEXT("row %d column %d "), Sample.Row, Sample.Col);
		TestNearlyEqual(Label + TEXT("along"), Field.Along[At], Sample.U, 1.e-5f);
		TestNearlyEqual(Label + TEXT("across"), Field.Across[At], Sample.V, 1.e-5f);
		TestNearlyEqual(Label + TEXT("depth"), Field.Depth[At], Sample.H, 1.e-5f);
		TestNearlyEqual(Label + TEXT("foam"), Field.Foam[At], Sample.Foam, 1.e-5f);
		TestNearlyEqual(Label + TEXT("travel"), Field.Travel[Sample.Row], Sample.Travel, 1.e-5f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRiverConservationTest, "DreamWater.RiverFlow.Conservation", DreamWater::RiverFlowTests::Flags)
bool FDreamRiverConservationTest::RunTest(const FString& Parameters)
{
	FDreamRiverFlow Field;
	DreamWater::RiverFlowTests::BakeSurvey(Field);
	if (!TestTrue(TEXT("reach is open"), Field.bOpen))
	{
		return false;
	}
	for (int32 Row = 0; Row < Field.Rows; ++Row)
	{
		double Flux = 0.0;
		for (int32 Col = 0; Col < Field.Columns; ++Col)
		{
			const int32 At = Row * Field.Columns + Col;
			const float H = Field.Depth[At];
			const float U = Field.Along[At];
			const float V = Field.Across[At];
			const float Foam = Field.Foam[At];
			if (!FMath::IsFinite(H) || !FMath::IsFinite(U) || !FMath::IsFinite(V) || !FMath::IsFinite(Foam) ||
				H < 0.f || FMath::Abs(V) > U || Foam < 0.f || Foam > 1.f || (H == 0.f && (U != 0.f || Foam != 0.f)))
			{
				AddError(FString::Printf(TEXT("Invalid transport at row %d column %d"), Row, Col));
				return false;
			}
			Flux += double(H) * U * 0.125;
		}
		TestNearlyEqual(FString::Printf(TEXT("row %d discharge"), Row), Flux, 1.25, 1.e-6);
		if (Row > 0)
		{
			TestTrue(TEXT("travel increases downstream"), Field.Travel[Row] > Field.Travel[Row - 1]);
		}
	}
	FDreamRiverFlow Repeat;
	DreamWater::RiverFlowTests::BakeSurvey(Repeat);
	TestTrue(TEXT("deterministic output"), Repeat.Depth == Field.Depth && Repeat.Along == Field.Along &&
		Repeat.Across == Field.Across && Repeat.Foam == Field.Foam && Repeat.Travel == Field.Travel);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRiverBlockedTest, "DreamWater.RiverFlow.Blockage", DreamWater::RiverFlowTests::Flags)
bool FDreamRiverBlockedTest::RunTest(const FString& Parameters)
{
	using namespace DreamWater::RiverFlowTests;
	FDreamRiverFlow Field;
	TArray<float> Bed;
	Bed.Init(0.5f, 17 * 9);
	Field.Bake(17, 9, 4.f, 2.f, 1.f, Bed, {});
	TestTrue(TEXT("clear water, no foam"), Field.bOpen && AllZero(Field.Foam) && AllZero(Field.Across));
	if (!TestEqual(TEXT("number of stations"), Field.Travel.Num(), 17))
	{
		return false;
	}
	TestNearlyEqual(TEXT("travel at four seconds"), Field.Travel.Last(), 2.08f, 1.e-6f);
	FDreamRiverStone Dam;
	Dam.S = 2.f;
	Dam.Radius = 1.5f;
	Field.Bake(17, 9, 4.f, 2.f, 1.f, Bed, { Dam });
	TestTrue(TEXT("solid dam shuts down all transport"), !Field.bOpen && Field.Depth.Num() == Bed.Num() &&
		AllZero(Field.Along) && AllZero(Field.Across) && AllZero(Field.Foam) && AllZero(Field.Travel));
	Field.Bake(17, 9, 4.f, 2.f, 0.f, Bed, {});
	TestTrue(TEXT("zero discharge leaves channel open"), Field.bOpen && AllZero(Field.Along) &&
		AllZero(Field.Across) && AllZero(Field.Foam) && AllZero(Field.Travel));
	for (int32 Col = 0; Col < 9; ++Col)
	{
		Bed[8 * 9 + Col] = -0.1f;
	}
	Field.Bake(17, 9, 4.f, 2.f, 1.f, Bed, {});
	TestTrue(TEXT("dry sill closes reach"), !Field.bOpen && AllZero(Field.Along) && AllZero(Field.Travel));
	Field.Bake(17, 8, 4.f, 2.f, 1.f, Bed, {});
	TestTrue(TEXT("mismatched bed clears previous bake"), !Field.bOpen && Field.Rows == 0 && Field.Depth.IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
