// Reference values from WateryJS src/offshore/spectrum.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors. See ThirdParty/WateryJS/LICENSE.

#include "DreamOcean.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamOceanReferenceTest, "DreamWater.Ocean.WateryJS",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamOceanReferenceTest::RunTest(const FString& Parameters)
{
	// From createOceanReference(createOceanSpectrum({n:64, lengths:[88,21,5.75],
	// swell:{height:1.38,period:4.25,heading:[-1,-.24]}, wind:{height:1.15,period:2.8,heading:[-.8,.72]}})).
	// Reconstruct the height channel of each band with periodic Catmull-Rom and
	// apply the same smooth peak limiter to the sum. Include seams and backwards time.
	struct FSample
	{
		float Time, X, Y, Z;
	};
	const FSample Samples[] = {
		{ 0.f, 0.f, 0.f, -.174017888f },
		{ 0.f, 3.8f, -3.6f, .197172834f },
		{ 0.f, 7.7f, -38.5f, -1.324242291f },
		{ 1.f, -6.f, 0.f, -.125912179f },
		{ 1.f, 3.8f, -3.6f, .329839349f },
		{ 2.5f, 3.8f, -3.6f, -.390465381f },
		{ 2.5f, -18.025f, 37.875f, -.100699772f },
		{ 6.f, 80.125f, -119.25f, .235081834f },
		{ 9.875f, -6.f, 0.f, .960576495f },
		{ -1.5f, -18.025f, 37.875f, -.035194617f },
		{ -3.f, -18.025f, 37.875f, .357337773f },
		{ -10.f, 3.8f, -3.6f, -.932782303f }
	};

	FDreamOcean Ocean;
	const float Initial = Ocean.Height(3.8f, -3.6f);
	for (const FSample& Sample : Samples)
	{
		Ocean.Update(Sample.Time);
		TestNearlyEqual(FString::Printf(TEXT("height at %.3f s (%.3f, %.3f)"), Sample.Time, Sample.X, Sample.Y),
			Ocean.Height(Sample.X, Sample.Y), Sample.Z, 2.e-5f);
	}
	Ocean.Update(0.f);
	TestEqual(TEXT("Scrubbing to the start reproduces the exact sample"), Ocean.Height(3.8f, -3.6f), Initial);
	FDreamOcean Other(127);
	TestFalse(TEXT("Seed changes the wave phases"), FMath::IsNearlyEqual(Other.Height(3.8f, -3.6f), Initial));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamOceanTravelTest, "DreamWater.Ocean.Travel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamOceanTravelTest::RunTest(const FString& Parameters)
{
	FDreamOcean Ocean;
	TArray<float> First;
	First.Reserve(80*80);
	double Power = 0.;
	float Peak = 0.f;
	for (int32 J = -40; J < 40; ++J)
	{
		for (int32 I = -40; I < 40; ++I)
		{
			const float Z = Ocean.Height(1.1f * I, 1.1f * J);
			First.Add(Z);
			Power += Z * Z;
			Peak = FMath::Max(Peak, FMath::Abs(Z));
		}
	}
	const double Rms = FMath::Sqrt(Power / First.Num());
	TestTrue(TEXT("RMS in metres"), Rms > .38 && Rms < .50);
	TestTrue(TEXT("Soft limit under extreme crests and troughs"), Peak > 1.2f && Peak < 1.4f);

	// The crest field should correlate more strongly with its translation towards
	// the viewer than with the same translation in the opposite direction.
	Ocean.Update(.2f);
	double Towards = 0., Away = 0.;
	int32 Index = 0;
	for (int32 J = -40; J < 40; ++J)
	{
		for (int32 I = -40; I < 40; ++I)
		{
			const float Z = First[Index++];
			Towards += FMath::Square(Z - Ocean.Height(1.1f * I - .8f, 1.1f * J));
			Away += FMath::Square(Z - Ocean.Height(1.1f * I + .8f, 1.1f * J));
		}
	}
	TestTrue(TEXT("Predominant direction is -X"), Towards < .5 * Away);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
