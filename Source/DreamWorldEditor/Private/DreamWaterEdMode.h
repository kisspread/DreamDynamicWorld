// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "Tools/LegacyEdModeWidgetHelpers.h"
#include "DreamWaterEdMode.generated.h"

class ADreamRiver;
class SWidget;
struct FViewportCursorLocation;

/** Hold the draft outside the level until Enter. One transaction owns the whole river. */
struct FDreamWaterCourse
{
	TArray<FVector> Ground;
	float WidthCm = 700.f;
	float DepthCm = 65.f;
	float Discharge = 2.7f;
	float OffsetCm = 5.f;

	FVector Surface(FVector Hit) const;
	bool Append(FVector Hit);
	ADreamRiver* Place(UWorld& World, bool bSelect) const;
};

/** Level Editor > Modes > Dream Water. The asset editor subsystem discovers the mode's CDO. */
UCLASS(Transient)
class UDreamWaterEdMode final : public UBaseLegacyWidgetEdMode
{
	GENERATED_BODY()

public:
	static const FEditorModeID ModeId;
	UDreamWaterEdMode();

	virtual void Enter() override;
	virtual void Exit() override;
	virtual void MapChangeNotify() override;
	virtual bool MouseMove(FEditorViewportClient* Client, FViewport* Viewport, int32 X, int32 Y) override;
	virtual bool MouseLeave(FEditorViewportClient* Client, FViewport* Viewport) override;
	virtual bool HandleClick(FEditorViewportClient* Client, HHitProxy* Proxy, const FViewportClick& Click) override;
	virtual bool InputKey(FEditorViewportClient* Client, FViewport* Viewport, FKey Key, EInputEvent Event) override;
	virtual void Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI) override;
	virtual bool ShouldDrawWidget() const override { return !bDrawing && Super::ShouldDrawWidget(); }
	virtual bool AllowsViewportDragTool() const override { return !bDrawing; }
	virtual bool GetCursor(EMouseCursor::Type& Cursor) const override;

	TSharedRef<SWidget> MakePanel();

protected:
	virtual void CreateToolkit() override;

private:
	void SetDrawing(bool bNewDrawing);
	void RemoveLast();
	void Finish();
	void UpdateSelection(bool bApply, bool bBind);
	bool Pick(const FViewportCursorLocation& Ray, FVector& OutGround) const;
	FText GetStatus() const;
	FDreamWaterCourse Course;
	TOptional<FVector> Hover;
	FText Message;
	bool bDrawing = true;
};
