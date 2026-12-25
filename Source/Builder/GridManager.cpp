#include "GridManager.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AGridManager::AGridManager()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;
#endif

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	GroundPlaneMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundPlaneMesh"));
	GroundPlaneMesh->SetupAttachment(SceneRoot);
	GroundPlaneMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GroundPlaneMesh->SetCollisionObjectType(ECC_WorldStatic);
	GroundPlaneMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	GroundPlaneMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GroundPlaneMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	GroundPlaneMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	GroundPlaneMesh->SetVisibility(false);
	GroundPlaneMesh->SetHiddenInGame(true);

	NonRoadGroundISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("NonRoadGroundISM"));
	NonRoadGroundISM->SetupAttachment(SceneRoot);
	NonRoadGroundISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NonRoadGroundISM->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMeshFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMeshFinder.Succeeded())
	{
		GroundPlaneMesh->SetStaticMesh(PlaneMeshFinder.Object);
		NonRoadGroundISM->SetStaticMesh(PlaneMeshFinder.Object);
	}
}

void AGridManager::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateGroundPlane();
}

void AGridManager::BeginPlay()
{
	Super::BeginPlay();
	UpdateGroundPlane();
	// Actors begin play in any order: if the simulation already set up the grid and placed the town, keep its cells.
	if (!bGridReady)
	{
		ResetGrid();
	}
}

void AGridManager::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bDrawDebugGrid)
	{
		DrawDebugGridLines();
	}
}

bool AGridManager::ShouldTickIfViewportsOnly() const
{
	return bDrawDebugGrid;
}

#if WITH_EDITOR
void AGridManager::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	UpdateGroundPlane();
}
#endif

void AGridManager::UpdateGroundPlane()
{
	GridSizeX = FMath::Max(1, GridSizeX);
	GridSizeY = FMath::Max(1, GridSizeY);
	TileSize = FMath::Max(10.0f, TileSize);

	if (!GroundPlaneMesh)
	{
		return;
	}

	// Engine/BasicShapes/Plane is 100x100 Unreal Units centered at local origin.
	const float ScaleX = (static_cast<float>(GridSizeX) * TileSize) / 100.0f;
	const float ScaleY = (static_cast<float>(GridSizeY) * TileSize) / 100.0f;
	GroundPlaneMesh->SetRelativeLocation(FVector::ZeroVector);
	GroundPlaneMesh->SetRelativeScale3D(FVector(ScaleX, ScaleY, 1.0f));
	GroundPlaneMesh->SetMaterial(0, nullptr);
	GroundPlaneMesh->SetVisibility(false);
	GroundPlaneMesh->SetHiddenInGame(true);

	if (NonRoadGroundISM)
	{
		if (!GroundMaterial)
		{
			GroundMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBuilder/Materials/M_GridGround.M_GridGround"));
		}

		if (GroundMaterial)
		{
			NonRoadGroundISM->SetMaterial(0, GroundMaterial);
		}
	}
}

void AGridManager::ResetGrid()
{
	OccupancyMap.Empty(GridSizeX * GridSizeY);
	for (int32 Y = 0; Y < GridSizeY; ++Y)
	{
		for (int32 X = 0; X < GridSizeX; ++X)
		{
			OccupancyMap.Add(FIntPoint(X, Y), false);
		}
	}
	bGridReady = true;
}

FVector AGridManager::GetGridOriginWorld() const
{
	const float TotalWidth = static_cast<float>(GridSizeX) * TileSize;
	const float TotalHeight = static_cast<float>(GridSizeY) * TileSize;
	return GetActorLocation() - FVector(TotalWidth * 0.5f, TotalHeight * 0.5f, 0.0f);
}

float AGridManager::GetGroundZ() const
{
	return GetActorLocation().Z;
}

FIntPoint AGridManager::WorldToGrid(FVector WorldLocation) const
{
	const FVector Origin = GetGridOriginWorld();
	const float LocalX = WorldLocation.X - Origin.X;
	const float LocalY = WorldLocation.Y - Origin.Y;

	const int32 CellX = FMath::FloorToInt(LocalX / TileSize);
	const int32 CellY = FMath::FloorToInt(LocalY / TileSize);
	return FIntPoint(CellX, CellY);
}

FVector AGridManager::GridToWorld(FIntPoint GridCoords) const
{
	const FVector Origin = GetGridOriginWorld();
	const float WorldX = Origin.X + (static_cast<float>(GridCoords.X) + 0.5f) * TileSize;
	const float WorldY = Origin.Y + (static_cast<float>(GridCoords.Y) + 0.5f) * TileSize;
	return FVector(WorldX, WorldY, GetGroundZ());
}

bool AGridManager::IsCellInBounds(FIntPoint GridCoords) const
{
	return GridCoords.X >= 0 && GridCoords.X < GridSizeX
		&& GridCoords.Y >= 0 && GridCoords.Y < GridSizeY;
}

bool AGridManager::IsCellValidAndFree(FIntPoint GridCoords) const
{
	if (!IsCellInBounds(GridCoords))
	{
		return false;
	}

	const bool* bOccupied = OccupancyMap.Find(GridCoords);
	return bOccupied == nullptr || !(*bOccupied);
}

void AGridManager::SetCellOccupied(FIntPoint GridCoords, bool bOccupied)
{
	if (!IsCellInBounds(GridCoords))
	{
		return;
	}

	OccupancyMap.FindOrAdd(GridCoords) = bOccupied;
}

FIntPoint AGridManager::ClampCellToBounds(FIntPoint GridCoords) const
{
	return FIntPoint(
		FMath::Clamp(GridCoords.X, 0, GridSizeX - 1),
		FMath::Clamp(GridCoords.Y, 0, GridSizeY - 1));
}

void AGridManager::DrawDebugGridLines() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Origin = GetGridOriginWorld();
	const float TotalWidth = static_cast<float>(GridSizeX) * TileSize;
	const float TotalHeight = static_cast<float>(GridSizeY) * TileSize;
	const float LineZ = GetGroundZ() + 0.75f;
	const FColor DrawColor = GridLineColor.ToFColor(true);

	for (int32 X = 0; X <= GridSizeX; ++X)
	{
		const float PosX = Origin.X + static_cast<float>(X) * TileSize;
		const FVector Start(PosX, Origin.Y, LineZ);
		const FVector End(PosX, Origin.Y + TotalHeight, LineZ);
		DrawDebugLine(World, Start, End, DrawColor, false, -1.0f, 0, GridLineThickness);
	}

	for (int32 Y = 0; Y <= GridSizeY; ++Y)
	{
		const float PosY = Origin.Y + static_cast<float>(Y) * TileSize;
		const FVector Start(Origin.X, PosY, LineZ);
		const FVector End(Origin.X + TotalWidth, PosY, LineZ);
		DrawDebugLine(World, Start, End, DrawColor, false, -1.0f, 0, GridLineThickness);
	}
}

TArray<FIntPoint> AGridManager::GetCellsOverlappedBySegment(FVector WorldStart, FVector WorldEnd, float RoadWidth) const
{
	TArray<FIntPoint> Result;

	// Use 40% of width as half-width to capture visually overlapped cells (including diagonals)
	// without falsely marking parallel neighbor cells along exact 0.5*TileSize boundaries.
	const float HalfWidth = FMath::Max(RoadWidth * 0.40f, 1.0f);
	const float HalfWidthSq = HalfWidth * HalfWidth;

	const FVector2D SegA(WorldStart.X, WorldStart.Y);
	const FVector2D SegB(WorldEnd.X, WorldEnd.Y);

	const FVector ExpandVec(HalfWidth, HalfWidth, 0.0f);
	const FVector MinWorld(
		FMath::Min(WorldStart.X, WorldEnd.X) - ExpandVec.X,
		FMath::Min(WorldStart.Y, WorldEnd.Y) - ExpandVec.Y,
		GetGroundZ());
	const FVector MaxWorld(
		FMath::Max(WorldStart.X, WorldEnd.X) + ExpandVec.X,
		FMath::Max(WorldStart.Y, WorldEnd.Y) + ExpandVec.Y,
		GetGroundZ());

	const FIntPoint MinCell = ClampCellToBounds(WorldToGrid(MinWorld));
	const FIntPoint MaxCell = ClampCellToBounds(WorldToGrid(MaxWorld));
	const FVector Origin = GetGridOriginWorld();

	for (int32 Y = MinCell.Y; Y <= MaxCell.Y; ++Y)
	{
		for (int32 X = MinCell.X; X <= MaxCell.X; ++X)
		{
			const FVector2D BoxMin(
				Origin.X + static_cast<float>(X) * TileSize,
				Origin.Y + static_cast<float>(Y) * TileSize);
			const FVector2D BoxMax(BoxMin.X + TileSize, BoxMin.Y + TileSize);

			if (DistanceSqSegmentToAABB2D(SegA, SegB, BoxMin, BoxMax) <= HalfWidthSq)
			{
				Result.Add(FIntPoint(X, Y));
			}
		}
	}

	return Result;
}

float AGridManager::DistanceSqSegmentToAABB2D(const FVector2D& SegA, const FVector2D& SegB, const FVector2D& BoxMin, const FVector2D& BoxMax)
{
	auto PointToAABBDistSq = [&](const FVector2D& P) -> float
	{
		const float DX = FMath::Max(0.0f, FMath::Max(BoxMin.X - P.X, P.X - BoxMax.X));
		const float DY = FMath::Max(0.0f, FMath::Max(BoxMin.Y - P.Y, P.Y - BoxMax.Y));
		return DX * DX + DY * DY;
	};

	const FVector2D Dir = SegB - SegA;
	const float DirLenSq = Dir.SizeSquared();
	if (DirLenSq <= KINDA_SMALL_NUMBER)
	{
		return PointToAABBDistSq(SegA);
	}

	// Quick slab test for exact intersection (distance == 0)
	float TMin = 0.0f;
	float TMax = 1.0f;
	auto CheckSlab = [&](float StartCoord, float DirCoord, float SlabMin, float SlabMax) -> bool
	{
		if (FMath::Abs(DirCoord) <= KINDA_SMALL_NUMBER)
		{
			return StartCoord >= SlabMin && StartCoord <= SlabMax;
		}
		float InvD = 1.0f / DirCoord;
		float T1 = (SlabMin - StartCoord) * InvD;
		float T2 = (SlabMax - StartCoord) * InvD;
		if (T1 > T2)
		{
			Swap(T1, T2);
		}
		TMin = FMath::Max(TMin, T1);
		TMax = FMath::Min(TMax, T2);
		return TMin <= TMax;
	};

	if (CheckSlab(SegA.X, Dir.X, BoxMin.X, BoxMax.X) && CheckSlab(SegA.Y, Dir.Y, BoxMin.Y, BoxMax.Y))
	{
		return 0.0f;
	}

	// Because both shapes are convex, the minimum distance between segment and AABB
	// occurs at endpoints, slab boundary crossings, or AABB corner projections onto the segment.
	float BestDistSq = FMath::Min(PointToAABBDistSq(SegA), PointToAABBDistSq(SegB));

	auto TestT = [&](float T)
	{
		const float ClampedT = FMath::Clamp(T, 0.0f, 1.0f);
		BestDistSq = FMath::Min(BestDistSq, PointToAABBDistSq(SegA + Dir * ClampedT));
	};

	if (FMath::Abs(Dir.X) > KINDA_SMALL_NUMBER)
	{
		TestT((BoxMin.X - SegA.X) / Dir.X);
		TestT((BoxMax.X - SegA.X) / Dir.X);
	}
	if (FMath::Abs(Dir.Y) > KINDA_SMALL_NUMBER)
	{
		TestT((BoxMin.Y - SegA.Y) / Dir.Y);
		TestT((BoxMax.Y - SegA.Y) / Dir.Y);
	}

	const FVector2D Corners[4] = {
		FVector2D(BoxMin.X, BoxMin.Y),
		FVector2D(BoxMax.X, BoxMin.Y),
		FVector2D(BoxMin.X, BoxMax.Y),
		FVector2D(BoxMax.X, BoxMax.Y)
	};
	for (const FVector2D& Corner : Corners)
	{
		TestT(FVector2D::DotProduct(Corner - SegA, Dir) / DirLenSq);
	}

	return BestDistSq;
}
