#include "DreamWhitewater.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamFoamTest,"DreamWater.Whitewater.Transport",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FDreamFoamTest::RunTest(const FString&)
{
	FDreamRiverFlow F;
	F.Rows=25;F.Columns=3;F.Depth.Init(1,75);F.Along.Init(1,75);F.Across.Init(0,75);F.bOpen=true;
	TArray<float> Source; Source.Init(0,75); Source[10]=80;
	FDreamWhitewater B;
	TestTrue(TEXT("Emit"),B.Advance(F,1,1,Source,1.f/24));
	const float First=B.Coverage()[10]; Source[10]=0;
	TestTrue(TEXT("Fresh"),First>.95f);
	B.Advance(F,1,1,Source,0);
	TestEqual(TEXT("Pause"),B.Coverage()[10],First);
	B.Advance(F,1,1,Source,.25f,1);
	TestNearlyEqual(TEXT("Advect six rows and decay"),B.Coverage()[28],First*FMath::Exp(-.25f),1.e-5f);
	F.Depth[31]=0;
	B.Advance(F,1,1,Source,1.f/24);
	TestEqual(TEXT("Dry bed"),B.Coverage()[31],0.f);
	F.bOpen=false;
	B.Advance(F,1,1,Source,.1f);
	TestTrue(TEXT("Blocked"),!B.Coverage().ContainsByPredicate([](float V){return V!=0.f;}));
	return true;
}
#endif
