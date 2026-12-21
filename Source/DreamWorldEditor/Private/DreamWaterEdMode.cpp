// Copyright DreamMoon. All Rights Reserved.

#include "DreamWaterEdMode.h"

#include "DreamRiver.h"
#include "CollisionQueryParams.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "EditorViewportClient.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "LevelUtils.h"
#include "SceneManagement.h"
#include "ScopedTransaction.h"
#include "Selection.h"
#include "UnrealClient.h"
#include "Styling/AppStyle.h"
#include "Toolkits/BaseToolkit.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DreamWaterEdMode"

const FEditorModeID UDreamWaterEdMode::ModeId(TEXT("EM_DreamWater"));

namespace DreamWaterAuthoring
{
	const FText Name = LOCTEXT("Mode", "Dream Water");

	class FToolkit final : public FModeToolkit
	{
	public:
		virtual void Init(const TSharedPtr<IToolkitHost>& Host, TWeakObjectPtr<UEdMode> InMode) override
		{
			Panel = CastChecked<UDreamWaterEdMode>(InMode.Get())->MakePanel();
			FModeToolkit::Init(Host, InMode);
		}

		virtual FName GetToolkitFName() const override { return TEXT("DreamWater"); }
		virtual FText GetBaseToolkitName() const override { return DreamWaterAuthoring::Name; }
		virtual TSharedPtr<SWidget> GetInlineContent() const override { return Panel; }

	private:
		TSharedPtr<SWidget> Panel;
	};

	static bool CanEdit(const UWorld* World, ULevel* Level)
	{
		return GEditor && !GEditor->PlayWorld && World && World->WorldType == EWorldType::Editor
			&& !World->bIsTearingDown && IsValid(Level) && !FLevelUtils::IsLevelLocked(Level);
	}

	// Return no target for a multi-river selection. Never choose an arbitrary river.
	static ADreamRiver* Selected(const UWorld* World, TArray<AActor*>* Meshes = nullptr)
	{
		if (!GEditor || !World) return nullptr;
		ADreamRiver* Target = nullptr;
		for (FSelectionIterator It = GEditor->GetSelectedActorIterator(); It; ++It)
		{
			AActor* Actor = Cast<AActor>(*It);
			if (!IsValid(Actor) || Actor->GetWorld() != World) continue;
			if (ADreamRiver* River = Cast<ADreamRiver>(Actor))
			{
				if (Target) return nullptr;
				Target = River;
			}
			else if (Meshes)
			{
				TInlineComponentArray<UStaticMeshComponent*> Components(Actor);
				for (UStaticMeshComponent* Component : Components)
				{
					if (Component->GetStaticMesh() && !Component->IsEditorOnly())
					{
						Meshes->Add(Actor);
						break;
					}
				}
			}
		}
		return Target;
	}
}

FVector FDreamWaterCourse::Surface(FVector Hit) const
{
	Hit.Z = (Ground.IsEmpty() ? Hit.Z : Ground[0].Z) + OffsetCm;
	return Hit;
}

bool FDreamWaterCourse::Append(FVector Hit)
{
	if (Hit.ContainsNaN() || (!Ground.IsEmpty() && FVector::DistSquared2D(Ground.Last(), Hit) < 1.))
		return false;
	Ground.Add(Hit);
	return true;
}

ADreamRiver* FDreamWaterCourse::Place(UWorld& World, bool bSelect) const
{
	if (Ground.Num() < 2 || !DreamWaterAuthoring::CanEdit(&World, World.GetCurrentLevel())) return nullptr;
	TArray<FVector> Points;
	Points.Reserve(Ground.Num());
	for (const FVector& Hit : Ground) Points.Add(Surface(Hit));

	FScopedTransaction Transaction(LOCTEXT("Place", "Draw Dream River"));
	ADreamRiver* River = Cast<ADreamRiver>(GEditor->AddActor(World.GetCurrentLevel(),
		ADreamRiver::StaticClass(), FTransform(Points[0]), true, RF_Transactional, bSelect));
	if (!River)
	{
		Transaction.Cancel();
		return nullptr;
	}

	River->Modify();
	River->GetRiverSpline()->Modify();
	River->WidthCm = WidthCm;
	River->DepthCm = DepthCm;
	River->Discharge = Discharge;
	River->SetCourse(Points);
	River->MarkPackageDirty();
	return River;
}

UDreamWaterEdMode::UDreamWaterEdMode()
{
	Info = FEditorModeInfo(ModeId, DreamWaterAuthoring::Name,
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.PlaceActors"), true);
}

void UDreamWaterEdMode::CreateToolkit()
{
	Toolkit = MakeShared<DreamWaterAuthoring::FToolkit>();
}

void UDreamWaterEdMode::Enter()
{
	Super::Enter();
	SetDrawing(true);
}

void UDreamWaterEdMode::Exit()
{
	SetDrawing(false);
	Super::Exit();
}

void UDreamWaterEdMode::MapChangeNotify()
{
	SetDrawing(true);
}

void UDreamWaterEdMode::SetDrawing(bool bNewDrawing)
{
	bDrawing = bNewDrawing;
	Course.Ground.Reset();
	Hover.Reset();
	Message = FText::GetEmpty();
	if (GEditor) GEditor->RedrawLevelEditingViewports();
}

void UDreamWaterEdMode::RemoveLast()
{
	if (!Course.Ground.IsEmpty()) Course.Ground.Pop();
	Message = FText::GetEmpty();
	GEditor->RedrawLevelEditingViewports();
}

void UDreamWaterEdMode::Finish()
{
	if (Course.Ground.Num() < 2)
	{
		Message = LOCTEXT("Short", "Click at least two different points on the ground.");
		return;
	}
	if (!GetWorld() || !Course.Place(*GetWorld(), true))
	{
		Message = LOCTEXT("Locked", "Could not place a river. Choose an unlocked level outside Play.");
		return;
	}
	SetDrawing(false);
}

void UDreamWaterEdMode::UpdateSelection(bool bApply, bool bBind)
{
	TArray<AActor*> Meshes;
	ADreamRiver* River = DreamWaterAuthoring::Selected(GetWorld(), bBind ? &Meshes : nullptr);
	if (!River || !DreamWaterAuthoring::CanEdit(GetWorld(), River->GetLevel()))
	{
		Message = LOCTEXT("SelectOne", "Select one river in an unlocked level outside Play.");
		return;
	}

	if (bBind)
	{
		// A hard actor reference cannot cross streaming levels.
		Meshes.RemoveAll([River](AActor* Actor) {
			return Actor->GetLevel() != River->GetLevel() || River->Obstacles.Contains(Actor);
		});
		if (Meshes.IsEmpty())
		{
			Message = LOCTEXT("None", "Ctrl-select new static meshes in the same level together with one river.");
			return;
		}
	}

	FScopedTransaction Transaction(bBind ? LOCTEXT("Add", "Add Dream River obstacles")
		: LOCTEXT("Rebuild", "Rebuild Dream River"));
	River->Modify();
	River->GetRiverSpline()->Modify();
	if (bApply)
	{
		River->WidthCm = Course.WidthCm;
		River->DepthCm = Course.DepthCm;
		River->Discharge = Course.Discharge;
	}
	for (AActor* Actor : Meshes) River->Obstacles.Add(Actor);
	River->RebuildRiver();
	River->MarkPackageDirty();
	Message = bBind ? FText::Format(LOCTEXT("Bound", "Added {0} obstacle(s)."), Meshes.Num())
		: LOCTEXT("Built", "Rebuilt the selected river.");
	GEditor->RedrawLevelEditingViewports();
}

bool UDreamWaterEdMode::Pick(const FViewportCursorLocation& Ray, FVector& OutGround) const
{
	UWorld* World = GetWorld();
	if (!World || !GEditor || GEditor->PlayWorld || Ray.GetViewportClient()->GetWorld() != World) return false;
	// Orthographic rays start halfway through the view volume.
	const FVector Extent = Ray.GetDirection() * 1.e7;
	const FVector Start = Ray.GetViewportClient()->IsPerspective() ? Ray.GetOrigin() : Ray.GetOrigin() - Extent;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DreamWaterGround), true);
	if (!World->LineTraceSingleByChannel(Hit, Start, Ray.GetOrigin() + Extent, ECC_Visibility, Params)) return false;
	OutGround = Hit.ImpactPoint;
	return true;
}

bool UDreamWaterEdMode::MouseMove(FEditorViewportClient* Client, FViewport* Viewport, int32 X, int32 Y)
{
	if (!bDrawing || !Client || !Viewport || Client->Viewport != Viewport) return false;
	FVector Point;
	Hover.Reset();
	if (Pick(Client->GetCursorWorldLocationFromMousePos(), Point)) Hover = Point;
	Viewport->InvalidateDisplay();
	return false;
}

bool UDreamWaterEdMode::MouseLeave(FEditorViewportClient* Client, FViewport* Viewport)
{
	Hover.Reset();
	if (Viewport) Viewport->InvalidateDisplay();
	return false;
}

bool UDreamWaterEdMode::GetCursor(EMouseCursor::Type& Cursor) const
{
	if (!bDrawing) return false;
	Cursor = EMouseCursor::Crosshairs;
	return true;
}

bool UDreamWaterEdMode::HandleClick(FEditorViewportClient* Client, HHitProxy* Proxy, const FViewportClick& Click)
{
	if (!bDrawing || Click.GetKey() != EKeys::LeftMouseButton || Click.IsAltDown() || Click.IsControlDown())
		return Super::HandleClick(Client, Proxy, Click);
	FVector Point;
	if (!Pick(Click, Point))
		Message = LOCTEXT("Miss", "Click ground that blocks the Visibility trace channel.");
	else if (!Course.Append(Point))
		Message = LOCTEXT("Duplicate", "Choose a different point.");
	else
	{
		Hover.Reset();
		Message = FText::GetEmpty();
	}
	GEditor->RedrawLevelEditingViewports();
	return true;
}

bool UDreamWaterEdMode::InputKey(FEditorViewportClient* Client, FViewport* Viewport, FKey Key, EInputEvent Event)
{
	if (Client && bDrawing && Event == IE_Pressed && !Client->IsAltPressed() && !Client->IsCtrlPressed())
	{
		if (Key == EKeys::Enter) { Finish(); return true; }
		if (Key == EKeys::BackSpace) { RemoveLast(); return true; }
		if (Key == EKeys::Escape) { SetDrawing(false); return true; }
	}
	return false;
}

void UDreamWaterEdMode::Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI)
{
	if (!bDrawing)
	{
		Super::Render(View, Viewport, PDI);
		return;
	}
	if (PDI->IsHitTesting()) return;
	const FLinearColor Cyan(.02f, .87f, 1.f);
	const FLinearColor Gold(1.f, .68f, .1f);
	const int32 Count = Course.Ground.Num() + (Hover.IsSet() ? 1 : 0);
	FVector Previous = FVector::ZeroVector;
	for (int32 I = 0; I < Count; ++I)
	{
		const bool bHover = I == Course.Ground.Num();
		const FVector Ground = bHover ? Hover.GetValue() : Course.Ground[I];
		const FVector Point = Course.Surface(Ground);
		const FLinearColor Tint = bHover ? Gold : Cyan;
		PDI->DrawPoint(Point, Tint, bHover ? 12.f : 9.f, SDPG_Foreground);
		PDI->DrawLine(Ground, Point, Tint, SDPG_Foreground);
		if (I > 0 && !Previous.Equals(Point, .01))
		{
			const FVector Direction = (Point - Previous).GetSafeNormal();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, Direction);
			const FVector Bank = Right * (.5 * Course.WidthCm);
			PDI->DrawLine(Previous, Point, Tint, SDPG_Foreground, 2.f, 0.f, true);
			PDI->DrawLine(Previous + Bank, Point + Bank, Tint, SDPG_Foreground);
			PDI->DrawLine(Previous - Bank, Point - Bank, Tint, SDPG_Foreground);
			const FVector Tip = (Point + Previous) * .5;
			const double Arrow = FMath::Min3(100., Course.WidthCm * .25, FVector::Dist(Point, Previous) * .3);
			PDI->DrawLine(Tip, Tip - (Direction + .55 * Right) * Arrow, Tint, SDPG_Foreground);
			PDI->DrawLine(Tip, Tip - (Direction - .55 * Right) * Arrow, Tint, SDPG_Foreground);
		}
		Previous = Point;
	}
}

FText UDreamWaterEdMode::GetStatus() const
{
	if (!Message.IsEmpty()) return Message;
	if (!bDrawing) return LOCTEXT("Select", "Select a river to edit, or start another course.");
	if (Course.Ground.IsEmpty()) return LOCTEXT("Start", "Click the ground to start at the upstream end.");
	return FText::Format(LOCTEXT("Draft", "{0} points   /   Water Z {1} cm"),
		Course.Ground.Num(), FMath::RoundToInt(Course.Surface(Course.Ground[0]).Z));
}

TSharedRef<SWidget> UDreamWaterEdMode::MakePanel()
{
	const TWeakObjectPtr<UDreamWaterEdMode> Mode(this);
	auto Field = [Mode](FText Label, float FDreamWaterCourse::* Member, float Min, float Max, float Step)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.2f).VAlign(VAlign_Center)
			[ SNew(STextBlock).Text(Label) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SSpinBox<float>).MinValue(Min).MaxValue(Max).Delta(Step).LinearDeltaSensitivity(3)
				.Value_Lambda([Mode, Member]() { return Mode.IsValid() ? Mode->Course.*Member : 0.f; })
				.OnValueChanged_Lambda([Mode, Member](float Value)
				{
					if (!Mode.IsValid()) return;
					Mode->Course.*Member = Value;
					if (GEditor) GEditor->RedrawLevelEditingViewports();
				})
			];
	};
	auto Action = [Mode](FText Label, TFunction<void(UDreamWaterEdMode&)> Callback)
	{
		return SNew(SButton).Text(Label).HAlign(HAlign_Center)
			.OnClicked_Lambda([Mode, Callback]()
			{
				if (Mode.IsValid()) Callback(*Mode.Get());
				return FReply::Handled();
			});
	};
	const auto Drawing = [Mode]() { return Mode.IsValid() && Mode->bDrawing; };
	const auto CanEdit = [Mode]() { return Mode.IsValid() && !Mode->bDrawing; };

	return SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(12.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont"))
				.Text(LOCTEXT("Course", "River course"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)
			[
				SNew(STextBlock).AutoWrapText(true)
				.Text(LOCTEXT("Guide", "Click downstream to add points. The first hit fixes the water level. Backspace removes a point, Esc cancels, Enter finishes."))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 7)
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FLinearColor(.32f, .82f, .95f))
				.Text_Lambda([Mode]() { return Mode.IsValid() ? Mode->GetStatus() : FText::GetEmpty(); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().Padding(0, 0, 2, 0)
				[
					SNew(SButton).HAlign(HAlign_Center)
					.Text_Lambda([Drawing]() { return Drawing() ? LOCTEXT("Cancel", "Cancel") : LOCTEXT("New", "Draw river"); })
					.OnClicked_Lambda([Mode]()
					{
						if (Mode.IsValid()) Mode->SetDrawing(!Mode->bDrawing);
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().Padding(2, 0)
				[
					SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("Back", "Back"))
					.IsEnabled_Lambda([Mode]() { return Mode.IsValid() && !Mode->Course.Ground.IsEmpty(); })
					.OnClicked_Lambda([Mode]() { if (Mode.IsValid()) Mode->RemoveLast(); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().Padding(2, 0, 0, 0)
				[
					SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("Finish", "Finish"))
					.IsEnabled_Lambda([Mode]() { return Mode.IsValid() && Mode->Course.Ground.Num() >= 2; })
					.OnClicked_Lambda([Mode]() { if (Mode.IsValid()) Mode->Finish(); return FReply::Handled(); })
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 2)
			[ Field(LOCTEXT("Offset", "Start offset (cm)"), &FDreamWaterCourse::OffsetCm, -10000, 10000, 1) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[ Field(LOCTEXT("Width", "Width (cm)"), &FDreamWaterCourse::WidthCm, 10, 100000, 10) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[ Field(LOCTEXT("Depth", "Depth (cm)"), &FDreamWaterCourse::DepthCm, 1, 10000, 1) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[ Field(LOCTEXT("Flow", "Flow (m³/s)"), &FDreamWaterCourse::Discharge, 0, 100000, .1f) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14)
			[ SNew(SSeparator) ]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SVerticalBox).IsEnabled_Lambda(CanEdit)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)
				[
					SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont")).AutoWrapText(true)
					.Text_Lambda([Mode]()
					{
						const ADreamRiver* River = Mode.IsValid() ? DreamWaterAuthoring::Selected(Mode->GetWorld()) : nullptr;
						if (!River) return LOCTEXT("Target", "Selected river");
						return FText::Format(LOCTEXT("Current", "{0}  /  {1} obstacle(s)"),
							FText::FromString(River->GetActorLabel()), River->Obstacles.Num());
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[
					Action(LOCTEXT("Read", "Read width, depth and flow"), [](UDreamWaterEdMode& M)
					{
						if (const ADreamRiver* River = DreamWaterAuthoring::Selected(M.GetWorld()))
						{
							M.Course.WidthCm = River->WidthCm;
							M.Course.DepthCm = River->DepthCm;
							M.Course.Discharge = River->Discharge;
							M.Message = LOCTEXT("ReadOK", "Loaded the selected river settings.");
						}
						else M.Message = LOCTEXT("ReadFail", "Select exactly one river.");
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[ Action(LOCTEXT("Apply", "Apply width, depth and flow"), [](UDreamWaterEdMode& M) { M.UpdateSelection(true, false); }) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[ Action(LOCTEXT("Refresh", "Rebuild with existing settings"), [](UDreamWaterEdMode& M) { M.UpdateSelection(false, false); }) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 3)
				[
					SNew(STextBlock).AutoWrapText(true)
					.Text(LOCTEXT("Meshes", "Ctrl-select static meshes with the river in the same level. Existing obstacles are kept."))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[ Action(LOCTEXT("Bind", "Add selected obstacles"), [](UDreamWaterEdMode& M) { M.UpdateSelection(false, true); }) ]
			]
		];
}

#undef LOCTEXT_NAMESPACE
