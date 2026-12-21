// Copyright DreamMoon. All Rights Reserved.

#include "DreamWaterEdMode.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "DreamRiver.h"
#include "Components/SplineComponent.h"
#include "Editor.h"
#include "EditorModeManager.h"
#include "Toolkits/BaseToolkit.h"
#include "Editor/Transactor.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Subsystems/AssetEditorSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWaterEdModeTest, "DreamWorld.Water.EditorMode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWaterEdModeTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("Editor engine"), GEditor)) return false;
	UAssetEditorSubsystem* Registry = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
	FEditorModeInfo Info;
	TestTrue(TEXT("Discoverable Dream Water mode"), Registry &&
		Registry->FindEditorModeInfo(UDreamWaterEdMode::ModeId, Info) && Info.IsVisible());

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!TestTrue(TEXT("Editor level outside PIE"), World && World->GetCurrentLevel() && !GEditor->PlayWorld))
		return false;

	FEditorModeTools& Modes = GLevelEditorModeTools();
	const bool bAlreadyActive = Modes.IsModeActive(UDreamWaterEdMode::ModeId);
	if (!bAlreadyActive) Modes.ActivateMode(UDreamWaterEdMode::ModeId);
	UEdMode* Mode = Modes.GetActiveScriptableMode(UDreamWaterEdMode::ModeId);
	TestTrue(TEXT("Mode has its own placement panel"), Mode && Mode->GetToolkit().IsValid() &&
		Mode->GetToolkit().Pin()->GetInlineContent().IsValid());
	if (!bAlreadyActive) Modes.DeactivateMode(UDreamWaterEdMode::ModeId);

	FDreamWaterCourse Course;
	Course.OffsetCm = 12.f;
	Course.DepthCm = 77.f;
	Course.WidthCm = 640.f;
	Course.Discharge = 3.5f;
	const FVector First(121000., 140000., 1600.);
	TestTrue(TEXT("Accept the first hit"), Course.Append(First));
	TestFalse(TEXT("Reject coincident XY"), Course.Append(First + FVector(0, 0, 500)));
	TestNull(TEXT("A single point cannot create an actor"), Course.Place(*World, false));
	Course.Append(First + FVector(2400, 350, -122));
	Course.Append(First + FVector(4760, 210, 130));
	TestTrue(TEXT("Preview stays at the first height plus the offset"),
		Course.Surface(Course.Ground.Last()).Z == First.Z + Course.OffsetCm);

	// Do not replace an existing redo branch or join an unrelated transaction.
	if (!GEditor->Trans || !GEditor->CanTransact() || GEditor->IsTransactionActive() || GEditor->Trans->GetUndoCount() != 0)
	{
		AddWarning(TEXT("Placement and Undo require an idle transactional editor with no pending Redo."));
		return true;
	}
	ULevel* Level = World->GetCurrentLevel();
	const FGuid Previous = GEditor->Trans->GetUndoContext(false).TransactionId;
	ADreamRiver* River = Course.Place(*World, false);
	if (!TestNotNull(TEXT("Place a river without changing selection"), River)) return false;
	const USplineComponent* Spline = River->GetRiverSpline();
	if (TestNotNull(TEXT("Placed river has a course"), Spline) &&
		TestEqual(TEXT("All three points"), Spline->GetNumberOfSplinePoints(), Course.Ground.Num()))
	{
		for (int32 I = 0; I < Course.Ground.Num(); ++I)
		{
			const FVector Position = Spline->GetLocationAtSplinePoint(I, ESplineCoordinateSpace::World);
			TestTrue(FString::Printf(TEXT("Point %d keeps XY and the fixed elevation"), I),
				Position.Equals(Course.Surface(Course.Ground[I]), .01));
		}
	}
	TestEqual(TEXT("Width"), River->WidthCm, Course.WidthCm);
	TestEqual(TEXT("Depth"), River->DepthCm, Course.DepthCm);
	TestEqual(TEXT("Discharge"), River->Discharge, Course.Discharge);

	const FVector Middle = First + FVector(2400,350,12);
	const FVector Margin = Middle + FVector(0,294,0);
	TestTrue(TEXT("Bend is inside"), River->Water->Covers(Middle));
	TestFalse(TEXT("Chord cutting the bend is outside"), River->Water->Covers(Middle - FVector(0,350,0)));
	TestFalse(TEXT("Not beyond the start"), River->Water->Covers(First - FVector(400,0,0)));
	TestTrue(TEXT("Wet shallow bank"), River->Water->Covers(Margin));
	TestTrue(TEXT("The bed rises at the bank"), River->Water->GetBottomHeightAt(Margin) > River->Water->GetBottomHeightAt(Middle));
	TestEqual(TEXT("Below the bank is not under water"), River->Water->GetDepthBelowSurface(Margin - FVector(0,0,70)), 0.f);

	const FTransactionContext Top = GEditor->Trans->GetUndoContext(false);
	const bool bOwnTransaction = Top.TransactionId.IsValid() && Top.TransactionId != Previous &&
		Top.Title.EqualTo(NSLOCTEXT("DreamWaterEdMode", "Place", "Draw Dream River"));
	const bool bUndone = bOwnTransaction && GEditor->UndoTransaction(false);
	TestTrue(TEXT("One Undo removes the placed actor"), bUndone && !Level->Actors.Contains(River));
	TestTrue(TEXT("Previous transaction preserved"), GEditor->Trans->GetUndoContext(false).TransactionId == Previous);
	if (IsValid(River) && Level->Actors.Contains(River)) World->EditorDestroyActor(River, false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
