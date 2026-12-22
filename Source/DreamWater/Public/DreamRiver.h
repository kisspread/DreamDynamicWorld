// Copyright DreamMoon. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/Actor.h"
#include "DreamWaterBody.h"
#include "DreamRiverFlow.h"
#include "DreamRiver.generated.h"

class UProceduralMeshComponent;
class USplineComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/** Use the wetted river footprint instead of the rectangular basin test. */
UCLASS()
class DREAMWATER_API UDreamRiverBody : public UDreamWaterBodyComponent
{
	GENERATED_BODY()
public:
	virtual bool Covers(FVector Position) const override;
	virtual float GetSurfaceHeight() const override;
	virtual float GetBottomHeightAt(FVector Position) const override;
};

/** One open, constant-width reach. The first point is upstream. UE distances are cm. */
UCLASS(BlueprintType)
class DREAMWATER_API ADreamRiver : public AActor
{
	GENERATED_BODY()

public:
	ADreamRiver();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="River")
	TObjectPtr<UDreamRiverBody> Water;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="River", meta=(ClampMin="10", ClampMax="100000", Units="cm"))
	float WidthCm = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="River", meta=(ClampMin="1", ClampMax="10000", Units="cm"))
	float DepthCm = 65.f;

	/** Cubic metres per second through each unobstructed section. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="River", meta=(ClampMin="0", DisplayName="Discharge (m³/s)"))
	float Discharge = 2.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="River", meta=(ClampMin="3", ClampMax="200", Units="cm"))
	float SampleSpacing = 8.f;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="River")
	TArray<TObjectPtr<AActor>> Obstacles;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="River")
	TObjectPtr<UMaterialInterface> RiverMaterial;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="River")
	bool bFlowOpen = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="River")
	int32 WetObstacles = 0;

	UFUNCTION(BlueprintPure, Category="Dream Water|River")
	USplineComponent* GetRiverSpline() const { return Course; }

	/** Replace the course, flattening control points to the first point's elevation. */
	UFUNCTION(BlueprintCallable, Category="Dream Water|River")
	void SetCourse(const TArray<FVector>& WorldPoints);

	UFUNCTION(BlueprintCallable, CallInEditor, Category="Dream Water|River")
	void RebuildRiver();

	/** Query at any height. Returns true over a wet cell. Velocity is world cm/s. */
	UFUNCTION(BlueprintPure, Category="Dream Water|River")
	bool SampleRiver(FVector Position, FVector& Velocity, float& LocalDepthCm, float& Foam) const;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

#if WITH_EDITOR
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
#endif

protected:
	virtual void BeginPlay() override;
private:
	UPROPERTY(VisibleAnywhere, Category="River")
	TObjectPtr<USplineComponent> Course;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UProceduralMeshComponent> Surface;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> RiverMID;

	FDreamRiverFlow Field;
	void RefreshIfChanged();
#if WITH_EDITOR
	FTSTicker::FDelegateHandle PreviewTick;
#endif
	FVector2D Project(const FVector& Position) const;
	uint32 InputHash() const;
	uint32 LastHash = 0;
	float LastMud = -1;
};
