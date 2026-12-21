// Reference data from WateryJS src/plunge.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors. See ThirdParty/WateryJS/LICENSE.

#include "DreamWaterfall.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamWater::SpillwayTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWaterfallReferenceTest, "DreamWater.Waterfall.WateryJS", DreamWater::SpillwayTests::Flags)
bool FDreamWaterfallReferenceTest::RunTest(const FString& Parameters)
{
	// createSpillway({start:0,centre:0}), createCascade({columns:41,rows:41,accelerate:false}).
	// The Three.js chart (x,y,z) maps to (Y,Z,X) here. Free sheet starts at row 15.
	const FDreamWaterfall Fall;
	const double Time = 2.125;
	const FDreamWaterfallLip Lip = Fall.LipAt(0.0);
	const FDreamWaterfallRelease Source = Fall.Release(Lip, Time);
	TestNearlyEqual(TEXT("crest"), Lip.Position.Z, 0.723214279806291, 1.e-8);
	TestNearlyEqual(TEXT("launch"), Source.Position.Z, 0.8377360499134073, 1.e-8);
	TestNearlyEqual(TEXT("discharge"), Source.Discharge, 0.15537335780218378, 1.e-8);
	TestNearlyEqual(TEXT("lateral velocity"), Source.Velocity.Y, -0.11730055183560527, 1.e-8);
	const FDreamWaterfallSample Hit = Fall.Impact(Lip, Time);
	TestNearlyEqual(TEXT("age of arriving packet"), Hit.Age, 0.38344514935839996, 1.e-8);
	TestNearlyEqual(TEXT("landing position"), Hit.Position.X, 0.6679923061120975, 1.e-8);
	TestNearlyEqual(TEXT("impact velocity"), Hit.Velocity.Z, -4.0746034499179125, 1.e-8);
	TestNearlyEqual(TEXT("impact energy"), Hit.Energy, 1.5028781426793438, 1.e-8);
	const FDreamWaterfallSample Sheet = Fall.Sheet(Lip, Time, Hit.Age, 0.4);
	TestNearlyEqual(TEXT("row 25 downstream"), Sheet.Position.X, 0.320720762, 1.e-6);
	TestNearlyEqual(TEXT("row 25 lateral"), Sheet.Position.Y, -0.017970558, 1.e-6);
	TestNearlyEqual(TEXT("row 25 height"), Sheet.Position.Z, 0.679364860, 1.e-6);
	TestNearlyEqual(TEXT("packed aeration"), 0.37 * Sheet.Coverage + 0.63 * Sheet.Air, 0.514008343, 1.e-6);
	const FDreamWaterfallLip Edge = Fall.LipAt(2.05);
	const FDreamWaterfallSample Hem = Fall.Sheet(Edge, Time, Fall.Impact(Edge, Time).Age, 1.0);
	TestNearlyEqual(TEXT("dry margin"), Hem.WetMargin, -0.011, 1.e-6);
	TestTrue(TEXT("opening exposes the receiving pool"), Hem.Coverage == 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWaterfallContinuityTest, "DreamWater.Waterfall.Continuity", DreamWater::SpillwayTests::Flags)
bool FDreamWaterfallContinuityTest::RunTest(const FString& Parameters)
{
	const FDreamWaterfall Fall(8.32, 2.37, 0.0, 1.7);
	int32 Wet = 0;
	int32 Dry = 0;
	int32 Thin = 0;
	double Fast = 0.0;
	double Slow = 100.0;
	for (int32 Column = 0; Column <= 128; ++Column)
	{
		const FDreamWaterfallLip Lip = Fall.LipAt(Fall.GetWidth() * (Column / 128.0 - 0.5));
		const FDreamWaterfallRelease Source = Fall.Release(Lip, 3.1);
		const FDreamWaterfallSample Hit = Fall.Impact(Lip, 3.1);
		const FDreamWaterfallSample Start = Fall.Sheet(Lip, 3.1, Hit.Age, 0.0);
		const FDreamWaterfallSample End = Fall.Sheet(Lip, 3.1, Hit.Age, 1.0);
		const FDreamWaterfallSample Inlet = Fall.Approach(Lip, 3.1, 0.0);
		if (!Start.Position.Equals(Inlet.Position, 1.e-7) || FMath::Abs(End.Position.Z) > 0.01 ||
			FMath::Abs(Hit.Position.Z) > 1.e-6 || End.Air < 0.0 || End.Air > 1.0)
		{
			AddError(FString::Printf(TEXT("Disconnected sheet at column %d"), Column));
			return false;
		}
		if (Start.WetMargin > 0.0)
		{
			++Wet;
			const FDreamWaterfallSample Packet = Fall.Flight(Source, Source.Duration);
			if (FMath::Abs(Packet.Thickness * Packet.Velocity.Size() - Source.Discharge) > 1.e-8 ||
				Packet.Thickness >= Start.Thickness)
			{
				AddError(FString::Printf(TEXT("Discharge or thinning error at column %d"), Column));
				return false;
			}
			Fast = FMath::Max(Fast, Start.Velocity.X);
			Slow = FMath::Min(Slow, Start.Velocity.X);
			Thin += Packet.Thickness < 0.02 ? 1 : 0;
		}
		else
		{
			++Dry;
		}
	}
	TestTrue(TEXT("sheet has torn edges, thin strands and a wet core"), Wet > 64 && Thin > 0 && Dry > 0);
	TestTrue(TEXT("irregular sill creates distinct tongues"), Fast > 1.5 * Slow);
	const FDreamWaterfall Cycle(4.1, 0.89, 0.0, 1.0, EDreamWaterfallFlow::Cycle);
	TestNearlyEqual(TEXT("seek backwards across cycle boundary"), Cycle.Head(-0.4), Cycle.Head(15.6), 1.e-8);
	TestTrue(TEXT("surge first, then ebb"), Cycle.Head(2.0) > Cycle.Head(4.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
