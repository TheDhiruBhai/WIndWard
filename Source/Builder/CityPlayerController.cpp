#include "CityPlayerController.h"

#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GridManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ACityPlayerController::ACityPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;

	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		BuildingMesh = CubeFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneFinder.Succeeded())
	{
		RoadMesh = PlaneFinder.Object;
	}
}

void ACityPlayerController::BeginPlay()
{
	Super::BeginPlay();

	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);

	GridManager = Cast<AGridManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AGridManager::StaticClass()));
	EnsureAssetsLoaded();
	EnsureGhostBuildingActor();
}

void ACityPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (!InputComponent)
	{
		return;
	}

	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ACityPlayerController::SelectBuildingMode);
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ACityPlayerController::SelectRoadMode);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ACityPlayerController::CancelRoadDrag);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ACityPlayerController::HandleLeftClick);
}

void ACityPlayerController::EnsureAssetsLoaded()
{
	if (!BuildingMesh)
	{
		BuildingMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!RoadMesh)
	{
		RoadMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	}
	if (!GhostBuildingMaterial)
	{
		GhostBuildingMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBuilder/Materials/M_GhostPreview.M_GhostPreview"));
	}
	if (!BuildingSolidMaterial)
	{
		BuildingSolidMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBuilder/Materials/M_BuildingSolid.M_BuildingSolid"));
	}
	if (!RoadTileMaterial)
	{
		RoadTileMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBuilder/Materials/M_RoadTile.M_RoadTile"));
	}
}

void ACityPlayerController::EnsureGhostBuildingActor()
{
	if (GhostBuildingActor || !GetWorld() || !BuildingMesh)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GhostBuildingActor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity, SpawnParams);
	if (!GhostBuildingActor)
	{
		return;
	}

	GhostBuildingActor->SetActorEnableCollision(false);
	UStaticMeshComponent* MeshComp = GhostBuildingActor->GetStaticMeshComponent();
	if (MeshComp)
	{
		MeshComp->SetMobility(EComponentMobility::Movable);
		MeshComp->SetStaticMesh(BuildingMesh);
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MeshComp->SetCastShadow(false);

		if (GhostBuildingMaterial)
		{
			GhostBuildingMID = MeshComp->CreateAndSetMaterialInstanceDynamicFromMaterial(0, GhostBuildingMaterial);
		}
	}

	GhostBuildingActor->SetActorHiddenInGame(true);
}

void ACityPlayerController::SelectBuildingMode()
{
	if (bIsDraggingRoad)
	{
		CancelRoadDrag();
	}

	CurrentMode = EPlacementMode::Building;
}

void ACityPlayerController::SelectRoadMode()
{
	CurrentMode = EPlacementMode::Road;
	if (GhostBuildingActor)
	{
		GhostBuildingActor->SetActorHiddenInGame(true);
	}
}

void ACityPlayerController::CancelRoadDrag()
{
	if (bIsDraggingRoad)
	{
		if (RoadPreviewActor)
		{
			RoadPreviewActor->Destroy();
			RoadPreviewActor = nullptr;
		}
		RoadPreviewMID = nullptr;
		bIsDraggingRoad = false;
	}
}

bool ACityPlayerController::TraceCursorToGround(FVector& OutHitLocation) const
{
	FVector WorldOrigin = FVector::ZeroVector;
	FVector WorldDirection = FVector::ZeroVector;
	if (!DeprojectMousePositionToWorld(WorldOrigin, WorldDirection))
	{
		return false;
	}

	const FVector TraceEnd = WorldOrigin + WorldDirection * 250000.0f;
	FHitResult HitResult;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CityCursorTrace), false);
	if (GhostBuildingActor)
	{
		QueryParams.AddIgnoredActor(GhostBuildingActor);
	}
	if (RoadPreviewActor)
	{
		QueryParams.AddIgnoredActor(RoadPreviewActor);
	}

	if (GetWorld()->LineTraceSingleByChannel(HitResult, WorldOrigin, TraceEnd, ECC_Visibility, QueryParams))
	{
		OutHitLocation = HitResult.Location;
		return true;
	}

	// Fallback mathematical ground-plane intersection so out-of-bounds cells still show a red ghost preview.
	if (GridManager && FMath::Abs(WorldDirection.Z) > KINDA_SMALL_NUMBER)
	{
		const float GroundZ = GridManager->GetGroundZ();
		const float T = (GroundZ - WorldOrigin.Z) / WorldDirection.Z;
		if (T > 0.0f)
		{
			OutHitLocation = WorldOrigin + WorldDirection * T;
			return true;
		}
	}

	return false;
}

void ACityPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!GridManager)
	{
		GridManager = Cast<AGridManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AGridManager::StaticClass()));
		if (!GridManager)
		{
			return;
		}
	}

	bHasValidCursorHit = TraceCursorToGround(LastGroundHitLocation);
	if (bHasValidCursorHit)
	{
		HoveredCell = GridManager->WorldToGrid(LastGroundHitLocation);
	}

	if (CurrentMode == EPlacementMode::Building)
	{
		if (bHasValidCursorHit)
		{
			UpdateBuildingPreview(LastGroundHitLocation);
		}
		else if (GhostBuildingActor)
		{
			GhostBuildingActor->SetActorHiddenInGame(true);
		}
	}
	else
	{
		if (GhostBuildingActor)
		{
			GhostBuildingActor->SetActorHiddenInGame(true);
		}

		if (bIsDraggingRoad && bHasValidCursorHit)
		{
			UpdateRoadPreview(LastGroundHitLocation);
		}
	}
}

void ACityPlayerController::UpdateBuildingPreview(const FVector& GroundLocation)
{
	EnsureGhostBuildingActor();
	if (!GhostBuildingActor || !GridManager)
	{
		return;
	}

	const FIntPoint Cell = GridManager->WorldToGrid(GroundLocation);
	const FVector SnappedCenter = GridManager->GridToWorld(Cell);
	const float TileSize = GridManager->TileSize;

	// Engine/BasicShapes/Cube is 100x100x100 centered at origin; lift by TileSize*0.5 to rest on the ground.
	const FVector GhostLoc = SnappedCenter + FVector(0.0f, 0.0f, TileSize * 0.5f);
	const FVector GhostScale(TileSize / 100.0f);

	GhostBuildingActor->SetActorLocationAndRotation(GhostLoc, FRotator::ZeroRotator);
	GhostBuildingActor->SetActorScale3D(GhostScale);
	GhostBuildingActor->SetActorHiddenInGame(false);

	const bool bIsFree = GridManager->IsCellValidAndFree(Cell);
	if (GhostBuildingMID)
	{
		GhostBuildingMID->SetVectorParameterValue(TEXT("Color"), bIsFree ? GhostFreeColor : GhostBlockedColor);
	}
}

void ACityPlayerController::UpdateRoadPreview(const FVector& GroundLocation)
{
	if (!RoadPreviewActor || !GridManager)
	{
		return;
	}

	const FIntPoint EndCell = GridManager->ClampCellToBounds(GridManager->WorldToGrid(GroundLocation));
	ApplyRoadTransformAndUV(RoadPreviewActor, RoadPreviewMID, RoadStartCell, EndCell);
}

void ACityPlayerController::ApplyRoadTransformAndUV(
	AStaticMeshActor* RoadActor,
	UMaterialInstanceDynamic* RoadMID,
	const FIntPoint& StartCell,
	const FIntPoint& EndCell) const
{
	if (!RoadActor || !GridManager)
	{
		return;
	}

	const FVector StartWorld = GridManager->GridToWorld(StartCell);
	const FVector EndWorld = GridManager->GridToWorld(EndCell);
	const FVector2D Delta2D(EndWorld.X - StartWorld.X, EndWorld.Y - StartWorld.Y);
	const float CenterDist = Delta2D.Size();

	const float TileSize = GridManager->TileSize;
	const float RoadLength = CenterDist + TileSize;
	const float RoadWidth = TileSize;

	FVector MidPoint = (StartWorld + EndWorld) * 0.5f;
	MidPoint.Z = GridManager->GetGroundZ() + RoadElevationOffset;

	const float YawDegrees = (CenterDist > KINDA_SMALL_NUMBER)
		? FMath::RadiansToDegrees(FMath::Atan2(Delta2D.Y, Delta2D.X))
		: 0.0f;

	// Engine/BasicShapes/Plane is 100x100 with U along local X and V along local Y.
	RoadActor->SetActorLocationAndRotation(MidPoint, FRotator(0.0f, YawDegrees, 0.0f));
	RoadActor->SetActorScale3D(FVector(RoadLength / 100.0f, RoadWidth / 100.0f, 1.0f));

	if (RoadMID)
	{
		const float UVTileLength = RoadLength / FMath::Max(TileSize, 1.0f);
		RoadMID->SetScalarParameterValue(TEXT("UVTileLength"), UVTileLength);
	}
}

void ACityPlayerController::HandleLeftClick()
{
	if (!GridManager)
	{
		return;
	}

	FVector ClickGroundLocation = LastGroundHitLocation;
	if (!TraceCursorToGround(ClickGroundLocation))
	{
		return;
	}

	const FIntPoint ClickedCell = GridManager->WorldToGrid(ClickGroundLocation);

	if (CurrentMode == EPlacementMode::Building)
	{
		if (GridManager->IsCellValidAndFree(ClickedCell))
		{
			PlaceBuildingAtCell(ClickedCell);
		}
		return;
	}

	// Mode 2: Road Placement
	if (!bIsDraggingRoad)
	{
		if (!GridManager->IsCellInBounds(ClickedCell))
		{
			return;
		}

		EnsureAssetsLoaded();
		if (!RoadMesh || !GetWorld())
		{
			return;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		RoadPreviewActor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity, SpawnParams);
		if (!RoadPreviewActor)
		{
			return;
		}

		UStaticMeshComponent* MeshComp = RoadPreviewActor->GetStaticMeshComponent();
		if (MeshComp)
		{
			MeshComp->SetMobility(EComponentMobility::Movable);
			MeshComp->SetStaticMesh(RoadMesh);
			MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			MeshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
			MeshComp->SetCastShadow(false);

			if (RoadTileMaterial)
			{
				RoadPreviewMID = MeshComp->CreateAndSetMaterialInstanceDynamicFromMaterial(0, RoadTileMaterial);
			}
		}

		RoadStartCell = ClickedCell;
		bIsDraggingRoad = true;
		ApplyRoadTransformAndUV(RoadPreviewActor, RoadPreviewMID, RoadStartCell, RoadStartCell);
	}
	else
	{
		// Second Left-Click: finalize road in place and mark all overlapped cells occupied.
		const FIntPoint EndCell = GridManager->ClampCellToBounds(ClickedCell);
		ApplyRoadTransformAndUV(RoadPreviewActor, RoadPreviewMID, RoadStartCell, EndCell);

		const FVector StartWorld = GridManager->GridToWorld(RoadStartCell);
		const FVector EndWorld = GridManager->GridToWorld(EndCell);
		const TArray<FIntPoint> OverlappedCells = GridManager->GetCellsOverlappedBySegment(StartWorld, EndWorld, GridManager->TileSize);
		for (const FIntPoint& Cell : OverlappedCells)
		{
			GridManager->SetCellOccupied(Cell, true);
		}

		RoadPreviewActor = nullptr;
		RoadPreviewMID = nullptr;
		bIsDraggingRoad = false;
	}
}

void ACityPlayerController::PlaceBuildingAtCell(const FIntPoint& Cell)
{
	EnsureAssetsLoaded();
	if (!GridManager || !BuildingMesh || !GetWorld())
	{
		return;
	}

	const float TileSize = GridManager->TileSize;
	const FVector SpawnLoc = GridManager->GridToWorld(Cell) + FVector(0.0f, 0.0f, TileSize * 0.5f);
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLoc, FVector(TileSize / 100.0f));

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* BuildingActor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), SpawnTransform, SpawnParams);
	if (!BuildingActor)
	{
		return;
	}

	UStaticMeshComponent* MeshComp = BuildingActor->GetStaticMeshComponent();
	if (MeshComp)
	{
		MeshComp->SetMobility(EComponentMobility::Movable);
		MeshComp->SetStaticMesh(BuildingMesh);
		MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		MeshComp->SetCollisionObjectType(ECC_WorldDynamic);
		MeshComp->SetCollisionResponseToAllChannels(ECR_Block);
		// Keep Visibility clear so cursor ground-plane traces pass cleanly behind tall buildings.
		MeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

		if (BuildingSolidMaterial)
		{
			MeshComp->SetMaterial(0, BuildingSolidMaterial);
		}
	}

	GridManager->SetCellOccupied(Cell, true);
}
