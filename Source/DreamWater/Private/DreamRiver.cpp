// Copyright DreamMoon. All Rights Reserved.
#include "DreamRiver.h"

#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshResources.h"
#include "UObject/ConstructorHelpers.h"

namespace DreamWater::River
{
	// Slice a rock at the actual waterline. A convex outline keeps the bake
	// independent of triangle ordering, unwelded UV seams and LOD tessellation.
	static TArray<FVector2D> Outline(TArray<FVector2D>& Points)
	{
		Points.Sort([](const FVector2D& A, const FVector2D& B){ return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
		TArray<FVector2D> Hull;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 Start = Hull.Num();
			for (int32 I = 0; I < Points.Num(); ++I)
			{
				const FVector2D P = Points[Side ? Points.Num()-1-I : I];
				if (Hull.Num()>Start && P.Equals(Hull.Last(), .0001)) continue;
				while (Hull.Num() >= Start+2 && FVector2D::CrossProduct(Hull.Last()-Hull.Last(1), P-Hull.Last()) <= 0.)
					Hull.Pop();
				Hull.Add(P);
			}
			if (Hull.Num()>Start) Hull.Pop();
		}
		return Hull;
	}

	static bool Slice(const UStaticMeshComponent& Component, double Z, TFunctionRef<FVector2D(FVector)> ToRiver,
		FDreamRiverStone& Stone)
	{
		const FBoxSphereBounds& Box = Component.Bounds;
		if (FMath::Abs(Box.Origin.Z-Z) >= Box.BoxExtent.Z) return false;
		const FVector2D Center = ToRiver(Box.Origin);
		Stone.S = Center.X;
		Stone.Y = Center.Y;
		Stone.Radius = .01 * FMath::Max(Box.BoxExtent.X, Box.BoxExtent.Y);
		const UStaticMesh* Mesh = Component.GetStaticMesh();
		if (!Mesh || Mesh->IsCompiling() || !Mesh->GetRenderData()) return false;
		if (Mesh->GetRenderData()->LODResources.IsEmpty()) return false;
		const FStaticMeshLODResources& LOD = Mesh->GetRenderData()->LODResources[0];
		const auto& Positions = LOD.VertexBuffers.PositionVertexBuffer;
		// A cooked mesh without retained CPU buffers still has usable bounds.
		if ((FPlatformProperties::RequiresCookedData() && !Mesh->bAllowCPUAccess) || !Positions.GetNumVertices() || !LOD.IndexBuffer.GetNumIndices())
			return Stone.Radius > .01f;
		const auto Indices = LOD.IndexBuffer.GetArrayView();
		const FTransform Xf = Component.GetComponentTransform();
		TArray<FVector2D> Points;
		for (int32 I = 0; I+2 < Indices.Num(); I+=3)
		{
			FVector A = Xf.TransformPosition(FVector(Positions.VertexPosition(Indices[I+2])));
			for (int32 K=0; K<3; ++K)
			{
				const FVector B = Xf.TransformPosition(FVector(Positions.VertexPosition(Indices[I+K])));
				if ((A.Z<Z) != (B.Z<Z))
					Points.Add(ToRiver(FMath::Lerp(A,B,(Z-A.Z)/(B.Z-A.Z))));
				A=B;
			}
		}
		Stone.Contour = Outline(Points);
		return Stone.Contour.Num() >= 3;
	}
}

bool UDreamRiverBody::Covers(FVector Position) const
{
	const ADreamRiver* River = Cast<ADreamRiver>(GetOwner());
	FVector Velocity;
	float DepthCm, Foam;
	return River && River->SampleRiver(Position, Velocity, DepthCm, Foam);
}

float UDreamRiverBody::GetSurfaceHeight() const
{
	return bMoveOwner ? Super::GetSurfaceHeight() : float(GetComponentLocation().Z) + GetLevelOffset();
}

float UDreamRiverBody::GetBottomHeightAt(FVector Position) const
{
	const ADreamRiver* River = Cast<ADreamRiver>(GetOwner());
	FVector Velocity;
	float DepthCm, Foam;
	return River && River->SampleRiver(Position, Velocity, DepthCm, Foam)
		? GetSurfaceHeight() - DepthCm : GetBottomHeight();
}

ADreamRiver::ADreamRiver()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .2f;
	Water = CreateDefaultSubobject<UDreamRiverBody>(TEXT("Water"));
	SetRootComponent(Water);
	Water->bCaustics = false;
	Course = CreateDefaultSubobject<USplineComponent>(TEXT("Course"));
	Course->SetupAttachment(Water);
	Course->SetLocationAtSplinePoint(1, FVector(1800,0,0), ESplineCoordinateSpace::Local);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultSurface(TEXT("/DreamDynamicWorld/Water/M_DreamRiver.M_DreamRiver"));
	RiverMaterial = DefaultSurface.Object;
}

void ADreamRiver::SetCourse(const TArray<FVector>& WorldPoints)
{
	if (WorldPoints.Num()<2) return;
	SetActorLocation(WorldPoints[0]);
	Course->ClearSplinePoints(false);
	for (FVector P : WorldPoints)
	{
		P.Z = WorldPoints[0].Z;
		Course->AddSplinePoint(P, ESplineCoordinateSpace::World, false);
	}
	Course->SetClosedLoop(false, false);
	Course->UpdateSpline();
#if WITH_EDITOR
	Course->bSplineHasBeenEdited = true;
#endif
	RebuildRiver();
}

FVector2D ADreamRiver::Project(const FVector& Position) const
{
	const FVector Flat(Position.X, Position.Y, Course->GetComponentLocation().Z);
	const float S = Course->GetDistanceAlongSplineAtLocation(Flat, ESplineCoordinateSpace::World);
	const FVector Here = Course->GetLocationAtDistanceAlongSpline(S, ESplineCoordinateSpace::World);
	const FVector Dir = Course->GetDirectionAtDistanceAlongSpline(S, ESplineCoordinateSpace::World).GetSafeNormal2D();
	const FVector Off = Flat - Here;
	// Keep the tangential residual at the two ends. A clamped closest-point
	// query alone would extend the river infinitely beyond its last station.
	const double Extra = (S<=.01f || S>=Course->GetSplineLength()-.01f) ? Off.Dot(Dir) : 0.;
	return FVector2D(S+Extra, Off.Dot(FVector::UpVector ^ Dir))*.01;
}

bool ADreamRiver::SampleRiver(FVector Position, FVector& Velocity, float& LocalDepthCm, float& Foam) const
{
	Velocity = FVector::ZeroVector;
	LocalDepthCm = Foam = 0;
	if (!Field.Rows || WidthCm<=0 || Course->GetSplineLength()<1.f) return false;
	const FVector2D P = Project(Position);
	const double U = P.X*100./Course->GetSplineLength(), V = P.Y*100./WidthCm+.5;
	if (U<0. || U>1. || V<0. || V>1.) return false;
	const int32 I = FMath::RoundToInt(U*(Field.Rows-1))*Field.Columns + FMath::Min(Field.Columns-1,int32(V*Field.Columns));
	LocalDepthCm = Field.Depth[I]*100;
	if (LocalDepthCm <= .1f) return false;
	const FVector Dir = Course->GetDirectionAtDistanceAlongSpline(P.X*100,ESplineCoordinateSpace::World).GetSafeNormal2D();
	Velocity = (Dir*Field.Along[I] + (FVector::UpVector ^ Dir)*Field.Across[I])*100;
	Foam = Field.Foam[I];
	return true;
}

uint32 ADreamRiver::InputHash() const
{
	uint32 Hash = GetTypeHash(GetActorTransform());
	auto Add = [&Hash](auto Value){ Hash = HashCombineFast(Hash, GetTypeHash(Value)); };
	Add(WidthCm); Add(DepthCm); Add(Discharge); Add(SampleSpacing); Add(RiverMaterial.Get());
	Add(FMath::RoundToInt(Water->GetLevelOffset()));
	for (int32 I=0; I<Course->GetNumberOfSplinePoints(); ++I)
	{
		Add(Course->GetLocationAtSplinePoint(I, ESplineCoordinateSpace::World));
		Add(Course->GetTangentAtSplinePoint(I, ESplineCoordinateSpace::World));
	}
	for (const auto& Obstacle : Obstacles)
	{
		if (!IsValid(Obstacle)) continue;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Obstacle.Get());
		for (auto* Part : Parts)
		{
			Add(Part->GetComponentTransform());
			Add(Part->GetStaticMesh());
			if (Part->GetStaticMesh()) Add(Part->GetStaticMesh()->IsCompiling());
		}
	}
	return Hash;
}

void ADreamRiver::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildRiver();
}

void ADreamRiver::BeginPlay()
{
	Super::BeginPlay();
	RebuildRiver();
}

void ADreamRiver::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshIfChanged();
}

#if WITH_EDITOR
// A non-realtime editor viewport does not tick actors. Keep the derived
// preview up to date even when a linked mesh moves with the view paused.
void ADreamRiver::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (IsRunningCommandlet() || IsTemplate() || PreviewTick.IsValid() ||
		!GetWorld() || GetWorld()->WorldType != EWorldType::Editor) return;
	TWeakObjectPtr<ADreamRiver> Weak(this);
	PreviewTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float)
	{
		ADreamRiver* River = Weak.Get();
		if (!River) return false;
		UWorld* World = River->GetWorld();
		if (World && !World->bIsTearingDown && River->HasActorRegisteredAllComponents()
			&& !IsGarbageCollecting() && !UE::IsSavingPackage())
		{
			River->RefreshIfChanged();
		}
		return true;
	}), .2f);
}

void ADreamRiver::PostUnregisterAllComponents()
{
	if (PreviewTick.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PreviewTick);
		PreviewTick.Reset();
	}
	Super::PostUnregisterAllComponents();
}
#endif

void ADreamRiver::RefreshIfChanged()
{
	if (!Surface || LastHash != InputHash()) RebuildRiver();
	if (RiverMID && !FMath::IsNearlyEqual(LastMud, Water->GetTurbidity()))
	{
		LastMud = Water->GetTurbidity();
		RiverMID->SetScalarParameterValue(TEXT("Turbidity"), LastMud);
	}
}

void ADreamRiver::RebuildRiver()
{
	if (!GetWorld() || IsTemplate()) return;
	if (!IsValid(Surface))
	{
		Surface = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient|RF_DuplicateTransient);
		Surface->SetupAttachment(Water);
		Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Surface->SetCastShadow(false);
		Surface->SetCanEverAffectNavigation(false);
		Surface->RegisterComponent();
	}
	LastHash = InputHash();
	Surface->ClearAllMeshSections();
	Field = FDreamRiverFlow();
	bFlowOpen = false;
	WetObstacles = 0;
	const float Length = Course->GetSplineLength();
	if (Length < 1 || WidthCm < 10 || DepthCm < 1 || Course->GetNumberOfSplinePoints() < 2) return;
	Water->Depth = DepthCm;
	const float Lift = Water->bMoveOwner ? 0.f : Water->GetLevelOffset();
	const float Depth = DepthCm + Water->GetLevelOffset();
	if (Depth <= .1f) return;
	const float Spacing = FMath::Clamp(SampleSpacing, 3.f, 200.f);
	const int32 Rows = FMath::Clamp(FMath::CeilToInt(Length/Spacing)+1,3,4096);
	const int32 Cols = FMath::Clamp(FMath::CeilToInt(WidthCm/Spacing)|1,17,129);
	TArray<FDreamRiverStone> Stones;
	for (const auto& Obstacle : Obstacles)
	{
		if (!IsValid(Obstacle) || Obstacle.Get()==this) continue;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Obstacle.Get());
		for (auto* Part : Parts)
		{
			FDreamRiverStone Stone;
			if (DreamWater::River::Slice(*Part, GetActorLocation().Z+Lift, [this](FVector Point){return Project(Point);}, Stone)
				&& Stone.S+Stone.Radius>=0 && Stone.S-Stone.Radius<=Length*.01f
				&& FMath::Abs(Stone.Y)-Stone.Radius<WidthCm*.005f)
				Stones.Add(MoveTemp(Stone));
		}
	}
	WetObstacles = Stones.Num();
	const int32 Count = Cols*Rows;
	TArray<float> Bed;
	Bed.SetNumUninitialized(Count);
	for (int32 I=0; I<Count; ++I)
	{
		const float Side = FMath::Abs(2.f*((I%Cols)+.5f)/Cols-1.f);
		Bed[I] = Depth*.01f*(1.f-.93f*FMath::SmoothStep(.61f,1.f,Side));
	}
	Field.Bake(Rows,Cols,Length*.01f,WidthCm*.01f,FMath::Max(0.f,Discharge),Bed,Stones);
	if (!Field.Rows) return;
	bFlowOpen = Field.bOpen;
	TArray<FVector> P,Normals;
	TArray<FVector2D> Chart, Flow, Hydraulic, Section;
	TArray<FProcMeshTangent> Tangents;
	TArray<int32> Tri;
	Tri.Reserve((Rows-1)*(Cols-1)*6);
	P.Reserve(Count); Chart.Reserve(Count); Flow.Reserve(Count);
	Hydraulic.Reserve(Count); Section.Reserve(Count); Tangents.Reserve(Count);
	Normals.Init(FVector::UpVector,Count);
	const float Activity = bFlowOpen ? FMath::Clamp(Discharge/(WidthCm*Depth*.0001f),0.f,1.f) : 0.f;
	for (int32 Row=0; Row<Rows; ++Row)
	{
		const float S = Length*Row/(Rows-1);
		FVector Center = Course->GetLocationAtDistanceAlongSpline(S,ESplineCoordinateSpace::Local);
		Center.Z = Lift;
		const FVector Dir = Course->GetDirectionAtDistanceAlongSpline(S,ESplineCoordinateSpace::Local).GetSafeNormal2D();
		const FVector Right = FVector::UpVector ^ Dir;
		for (int32 Col=0; Col<Cols; ++Col)
		{
			const int32 I=Row*Cols+Col;
			const float Y=WidthCm*((Col+.5f)/Cols-.5f);
			const float U=Field.Along[I], V=Field.Across[I];
			// Approximate standing bow from the obstacle bounds, with foam and current from the sliced grid.
			float Head=0, Contact=0;
			for (const FDreamRiverStone& Stone : Stones)
			{
				const float Radius=FMath::Max(.1f,Stone.Radius);
				const float X=(S*.01f-Stone.S)/Radius;
				const float B=(Y*.01f-Stone.Y)/Radius;
				if (FMath::Abs(B)>3 || FMath::Abs(X)>3) continue;
				const float D=FMath::Sqrt(X*X+B*B);
				const float Edge=FMath::Exp(-5.f*FMath::Abs(D-1.f));
				const float Bow=FMath::Exp(-FMath::Square((D-1.04f)*3.3f))*FMath::Clamp(-X,0.f,1.f);
				Head+=9.f*Bow-2.5f*Edge;
				Contact=FMath::Max(Contact,Edge);
			}
			const float Speed=FMath::Sqrt(U*U+V*V);
			const float Stage=Activity*(Head+FMath::Clamp((1-Speed*Speed)*1.8f,-7.f,2.f));
			P.Add(Center+Right*Y+FVector::UpVector*Stage);
			Tangents.Emplace(Dir,false);
			Chart.Emplace(S*.01,Y*.01);
			Flow.Emplace(U,V);
			Hydraulic.Emplace(Field.Foam[I],Field.Travel[Row]);
			Section.Emplace(Field.Depth[I],Activity*Contact);
			if (Row>0 && Col>0)
			{
				Tri.Append({I-Cols-1,I-Cols,I, I-Cols-1,I,I-1});
			}
		}
	}
	for (int32 I=0; I<Count; ++I)
	{
		const FVector Along=P[I+(I<Count-Cols)*Cols]-P[I-(I>=Cols)*Cols];
		const FVector Across=P[I+(I%Cols<Cols-1)]-P[I-(I%Cols>0)];
		Normals[I]=(Along^Across).GetSafeNormal();
	}
	Surface->CreateMeshSection_LinearColor(0,P,Tri,Normals,Chart,Flow,Hydraulic,Section,{},Tangents,false,false);
	if (RiverMaterial && (!RiverMID || RiverMID->Parent!=RiverMaterial))
	{
		RiverMID=UMaterialInstanceDynamic::Create(RiverMaterial,this);
		LastMud=Water->GetTurbidity();
		RiverMID->SetScalarParameterValue(TEXT("Turbidity"),LastMud);
	}
	Surface->SetMaterial(0,RiverMaterial ? RiverMID.Get() : nullptr);
}
