// Edge response adapted from WateryJS src/ice/fracture.js, revision 3218d93 (MIT).
// Copyright (c) 2026 Max Liebscher and WateryJS contributors.
// See ThirdParty/WateryJS/LICENSE in DreamDynamicWorld.

#include "DreamIceEdge.h"
#include "Misc/AutomationTest.h"

#include <cmath>
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamIceEdgeReferenceTest, "DreamWater.IceEdge.WateryJS",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamIceEdgeReferenceTest::RunTest(const FString& Parameters)
{
	// Direct Node samples of edgeResponse(t, {thickness: .016}) from 3218d93.
	FDreamIceEdge Edge;
	const auto Impact = Edge.Evaluate(1.62);
	constexpr double Tolerance = 1.e-9;
	TestNearlyEqual(TEXT("Split time"), Impact.SplitSeconds, 1.2360389319637777, Tolerance);
	TestNearlyEqual(TEXT("Release time"), Impact.ReleaseSeconds, 1.4536785012032094, Tolerance);
	TestNearlyEqual(TEXT("Opening"), Impact.Opened, .6094887571196704, Tolerance);
	TestNearlyEqual(TEXT("Deflection"), Impact.BendMetres, .001936, Tolerance);
	TestNearlyEqual(TEXT("Water rise"), Impact.RiseMetres, .011265512617943252, Tolerance);
	TestNearlyEqual(TEXT("Pitch"), Impact.PitchRadians, -.0739055689666889, Tolerance);
	TestNearlyEqual(TEXT("Release rebound"), Edge.Evaluate(1.95).DropMetres, .07196364198181761, Tolerance);
	TestNearlyEqual(TEXT("Unload"), Edge.Evaluate(3.3).Unload, .4674118517300889, Tolerance);
	TestNearlyEqual(TEXT("Reverse seek"), Edge.Evaluate(1.62).DropMetres, .018425116001761287, Tolerance);

	Edge.ThicknessMm = 8.;
	TestNearlyEqual(TEXT("Thin sheet splits under heel"), Edge.Evaluate(1.22).SplitSeconds, .8409810766927921, Tolerance);
	Edge.ThicknessMm = 22.;
	const auto Partial = Edge.Evaluate(2.);
	TestNearlyEqual(TEXT("Partial split"), Partial.SplitSeconds, 1.3325930038605447, Tolerance);
	TestTrue(TEXT("Crack without separation"), std::isinf(Partial.ReleaseSeconds) && Partial.DropMetres == 0.);
	Edge.ThicknessMm = 28.;
	const auto Intact = Edge.Evaluate(2.);
	TestTrue(TEXT("Thick sheet stays closed"), std::isinf(Intact.SplitSeconds) && Intact.Pressure == 0.);
	TestNearlyEqual(TEXT("Small elastic bend"), Intact.BendMetres, .0007183673469387755, Tolerance);

	Edge.ThicknessMm = 8.;
	Edge.Force = .8;
	Edge.HeelSeconds = .2;
	Edge.ToeSeconds = .9;
	Edge.DetachSeconds = 1.06;
	const auto Custom = Edge.Evaluate(1.23);
	TestNearlyEqual(TEXT("Custom force and timing"), Custom.Stress, 2.211884605901209, Tolerance);
	TestNearlyEqual(TEXT("Custom release"), Custom.ReleaseSeconds, 1.0027276041495194, Tolerance);
	TestNearlyEqual(TEXT("Custom recovery"), Custom.DropMetres, .02023883453813044, Tolerance);
	Edge.DetachSeconds = .25;
	TestTrue(TEXT("Early removal cancels split"), std::isinf(Edge.Evaluate(2.).SplitSeconds));
	Edge.DetachSeconds = std::numeric_limits<double>::infinity();
	TestEqual(TEXT("Maintained force"), Edge.Evaluate(4.).Unload, 0.);
	Edge.Force = 0.;
	const auto Idle = Edge.Evaluate(8.);
	TestTrue(TEXT("Zero load stays finite"), Idle.PitchRadians == 0. && Idle.WaveSeconds == -2. && Idle.Stress == 0.);
	return true;
}

#endif
