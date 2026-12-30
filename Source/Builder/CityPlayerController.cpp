#include "CityPlayerController.h"

#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GridManager.h"
#include "WindwardHUD.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/Engine.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "WindwardBuildingData.h"
#include "WindwardSimulation.h"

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
	Simulation = Cast<AWindwardSimulation>(UGameplayStatics::GetActorOfClass(GetWorld(), AWindwardSimulation::StaticClass()));
	if (!SelectedBuilding && BuildMenu.Num() > 0)
	{
		SelectedBuilding = BuildMenu[0];
	}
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

	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ACityPlayerController::HandleEscape);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ACityPlayerController::HandleLeftClick);

	// Every other key waits while the menu is open.
	auto BindGameKey = [this](const FKey& Key, void (ACityPlayerController::*Action)())
	{
		FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
		Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, [this, Action]()
		{
			const AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD());
			if (!Hud || !Hud->IsMenuOpen())
			{
				(this->*Action)();
			}
		});
		InputComponent->KeyBindings.Emplace(MoveTemp(Binding));
	};
	BindGameKey(EKeys::One, &ACityPlayerController::SelectBuildingMode);
	BindGameKey(EKeys::Two, &ACityPlayerController::SelectRoadMode);
	BindGameKey(EKeys::Three, &ACityPlayerController::SelectPowerLineMode);
	BindGameKey(EKeys::Four, &ACityPlayerController::SelectHomesZoneMode);
	BindGameKey(EKeys::Five, &ACityPlayerController::SelectIndustryZoneMode);
	BindGameKey(EKeys::Six, &ACityPlayerController::SelectBulldozeMode);
	BindGameKey(EKeys::Q, &ACityPlayerController::PreviousBuilding);
	BindGameKey(EKeys::E, &ACityPlayerController::NextBuilding);
	BindGameKey(EKeys::R, &ACityPlayerController::ToggleRotate);
	BindGameKey(EKeys::SpaceBar, &ACityPlayerController::TogglePause);
	BindGameKey(EKeys::T, &ACityPlayerController::CycleSpeed);
	BindGameKey(EKeys::H, &ACityPlayerController::ToggleGameUI);
	BindGameKey(EKeys::Zero, &ACityPlayerController::SelectInspectMode);
	BindGameKey(EKeys::O, &ACityPlayerController::CycleOverlay);
	BindGameKey(EKeys::G, &ACityPlayerController::ToggleGoalsPanel);
	BindGameKey(EKeys::M, &ACityPlayerController::ToggleTownHallPanel);
#if !UE_BUILD_SHIPPING
	// Demo keys. The Controls page of the menu lists them under the same condition.
	BindGameKey(EKeys::F9, &ACityPlayerController::WindwardNewGame);
	BindGameKey(EKeys::F10, &ACityPlayerController::DemoCleanEnergy);
#endif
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
	ResetActiveDrags();
	CurrentMode = EPlacementMode::Building;
}

void ACityPlayerController::SelectRoadMode()
{
	ResetActiveDrags();
	CurrentMode = EPlacementMode::Road;
	if (GhostBuildingActor)
	{
		GhostBuildingActor->SetActorHiddenInGame(true);
	}
}

void ACityPlayerController::ResetActiveDrags()
{
	bIsDraggingArea = false;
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

void ACityPlayerController::CancelRoadDrag()
{
	ResetActiveDrags();
	CurrentMode = EPlacementMode::Inspect;
	if (GhostBuildingActor)
	{
		GhostBuildingActor->SetActorHiddenInGame(true);
	}
	ClearPlumePreview();
}

void ACityPlayerController::HandleEscape()
{
	AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD());
	if (Hud && Hud->IsMenuOpen())
	{
		Hud->MenuBack();
	}
	else if (Hud && CurrentMode == EPlacementMode::Inspect && !bIsDraggingRoad && !bIsDraggingArea)
	{
		Hud->OpenMenu();
	}
	else
	{
		CancelRoadDrag();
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

	if (!Simulation)
	{
		Simulation = Cast<AWindwardSimulation>(UGameplayStatics::GetActorOfClass(GetWorld(), AWindwardSimulation::StaticClass()));
	}

	PlacementStatus.Reset();
	bHasValidCursorHit = TraceCursorToGround(LastGroundHitLocation);

	// The world ignores the mouse while it is over the UI.
	if (const AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD()))
	{
		float MX = 0.0f, MY = 0.0f;
		if (GetMousePosition(MX, MY) && Hud->IsOverUI(FVector2D(MX, MY)))
		{
			bHasValidCursorHit = false;
		}
	}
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

	UpdatePlumePreview();

	UpdateSelectionOutline();
}

void ACityPlayerController::UpdateSelectionOutline()
{
	FWindwardBuilding Sel;
	if (SelectedBuildingId != INDEX_NONE && Simulation && !Simulation->GetBuildingById(SelectedBuildingId, Sel))
	{
		SelectedBuildingId = INDEX_NONE;
	}
	if (SelectedBuildingId == OutlinedBuildingId)
	{
		return;
	}
	OutlinedBuildingId = SelectedBuildingId;
	if (OutlineISM)
	{
		OutlineISM->ClearInstances();
	}
	if (SelectedBuildingId == INDEX_NONE || !Simulation)
	{
		return;
	}
	if (!OutlineISM)
	{
		OutlineISM = MakeMarkerISM(TEXT("SelectionOutline"), LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), SelectionColor);
		if (!OutlineISM)
		{
			return;
		}
	}
	// Four thin bars around the footprint. The engine cube is 100 units wide, centred on its origin.
	const float Tile = GridManager->TileSize, Width = Tile * SelectionLineWidth;
	const FVector Center = GridManager->GridToWorld(Sel.Origin) + FVector((Sel.Size.X - 1) * Tile * 0.5f, (Sel.Size.Y - 1) * Tile * 0.5f, Width * 0.5f + 2.0f);
	const float HalfX = Sel.Size.X * Tile * 0.5f, HalfY = Sel.Size.Y * Tile * 0.5f;
	for (const float Side : { -1.0f, 1.0f })
	{
		OutlineISM->AddInstance(FTransform(FRotator::ZeroRotator, Center + FVector(0.0f, Side * HalfY, 0.0f), FVector(2.0f * HalfX + Width, Width, Width) / 100.0f), true);
		OutlineISM->AddInstance(FTransform(FRotator::ZeroRotator, Center + FVector(Side * HalfX, 0.0f, 0.0f), FVector(Width, 2.0f * HalfY + Width, Width) / 100.0f), true);
	}
}

void ACityPlayerController::UpdateBuildingPreview(const FVector& GroundLocation)
{
	EnsureGhostBuildingActor();
	if (!GhostBuildingActor || !GridManager)
	{
		return;
	}

	FIntPoint Cell = GridManager->WorldToGrid(GroundLocation);
	const float TileSize = GridManager->TileSize;

	// With the Windward simulation, the ghost covers the selected building's whole footprint, snapped to the nearest road.
	FIntPoint Size(1, 1);
	bool bRotated = bRotateBuilding;
	if (Simulation && SelectedBuilding)
	{
		ResolveBuildingPlacement(Cell, Cell, bRotated);
		Size = bRotated ? FIntPoint(SelectedBuilding->Footprint.Y, SelectedBuilding->Footprint.X) : SelectedBuilding->Footprint;
	}
	const FVector SnappedCenter = GridManager->GridToWorld(Cell) + FVector((Size.X - 1) * TileSize * 0.5f, (Size.Y - 1) * TileSize * 0.5f, 0.0f);

	// Engine/BasicShapes/Cube is 100x100x100 centered at origin; lift by TileSize*0.5 to rest on the ground.
	const FVector GhostLoc = SnappedCenter + FVector(0.0f, 0.0f, TileSize * 0.5f);
	const FVector GhostScale(Size.X * TileSize / 100.0f, Size.Y * TileSize / 100.0f, TileSize / 100.0f);

	GhostBuildingActor->SetActorLocationAndRotation(GhostLoc, FRotator::ZeroRotator);
	GhostBuildingActor->SetActorScale3D(GhostScale);
	GhostBuildingActor->SetActorHiddenInGame(false);

	bool bIsFree = GridManager->IsCellValidAndFree(Cell);
	if (Simulation && SelectedBuilding)
	{
		FText Reason;
		bIsFree = Simulation->CanPlaceBuilding(SelectedBuilding, Cell, bRotated, Reason, false, GetBuildOwner());
		const int32 Cost = Simulation->GetBuildCost(SelectedBuilding, GetBuildOwner());
		PlacementStatus = FString::Printf(TEXT("%s   %s   %s"), *SelectedBuilding->DisplayName.ToString(),
			Cost > 0 ? *FString::Printf(TEXT("%d coins"), Cost) : TEXT("Free"),
			bIsFree ? TEXT("Click to build") : *Reason.ToString());
		bPlacementOk = bIsFree;
	}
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

	const FIntPoint EndCell = ConstrainRoadEnd(RoadStartCell, GridManager->ClampCellToBounds(GridManager->WorldToGrid(GroundLocation)));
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

	if (AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD()))
	{
		float MX = 0.0f, MY = 0.0f;
		if (GetMousePosition(MX, MY) && Hud->HandleClick(FVector2D(MX, MY)))
		{
			return;
		}
	}

	FVector ClickGroundLocation = LastGroundHitLocation;
	if (!TraceCursorToGround(ClickGroundLocation))
	{
		return;
	}

	const FIntPoint ClickedCell = GridManager->WorldToGrid(ClickGroundLocation);

	if (CurrentMode == EPlacementMode::Inspect)
	{
		FWindwardBuilding B;
		SelectedBuildingId = (Simulation && Simulation->GetBuildingAt(ClickedCell, B)) ? B.Id : INDEX_NONE;
		return;
	}

	if (CurrentMode == EPlacementMode::Building)
	{
		if (Simulation && SelectedBuilding)
		{
			FIntPoint Origin;
			bool bRotated = bRotateBuilding;
			ResolveBuildingPlacement(ClickedCell, Origin, bRotated);
			FText Reason;
			const EWindwardOwner BuildOwner = GetBuildOwner();
			const int32 Cost = Simulation->GetBuildCost(SelectedBuilding, BuildOwner);
			if (!Simulation->CanPlaceBuilding(SelectedBuilding, Origin, bRotated, Reason, false, BuildOwner))
			{
				ShowMessage(Reason.ToString());
				return;
			}
			if (Simulation->PlaceBuilding(SelectedBuilding, Origin, bRotated, true, true, BuildOwner) != INDEX_NONE)
			{
				const FIntPoint Size = bRotated ? FIntPoint(SelectedBuilding->Footprint.Y, SelectedBuilding->Footprint.X) : SelectedBuilding->Footprint;
				const FLinearColor Gold(1.0f, 0.82f, 0.35f), Green(0.45f, 0.95f, 0.55f), Blue(0.55f, 0.8f, 1.0f);
				if (Cost > 0)
				{
					FloatText(Origin, Size, 1.6f, FString::Printf(TEXT("-%d coins"), Cost), Gold);
				}
				if (SelectedBuilding->MaxOutputKW > 0.0f)
				{
					FloatText(Origin, Size, 2.4f, FString::Printf(TEXT("+%.0f kW clean"), SelectedBuilding->MaxOutputKW), Green);
				}
				if (SelectedBuilding->Residents > 0)
				{
					FloatText(Origin, Size, 2.4f, FString::Printf(TEXT("+%d people"), SelectedBuilding->Residents), Blue);
				}
				if (SelectedBuilding->Role == EWindwardRole::Park)
				{
					FloatText(Origin, Size, 2.4f, TEXT("+ happiness nearby"), Green);
				}
			}
			return;
		}
		if (GridManager->IsCellValidAndFree(ClickedCell))
		{
			PlaceBuildingAtCell(ClickedCell);
		}
		return;
	}

	if (IsAreaMode())
	{
		HandleAreaClick(ClickedCell);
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
		const FIntPoint EndCell = ConstrainRoadEnd(RoadStartCell, GridManager->ClampCellToBounds(ClickedCell));
		ApplyRoadTransformAndUV(RoadPreviewActor, RoadPreviewMID, RoadStartCell, EndCell);

		const FVector StartWorld = GridManager->GridToWorld(RoadStartCell);
		const FVector EndWorld = GridManager->GridToWorld(EndCell);
		const TArray<FIntPoint> OverlappedCells = GridManager->GetCellsOverlappedBySegment(StartWorld, EndWorld, GridManager->TileSize);

		if (Simulation)
		{
			// Roads cost money and can't run through buildings.
			int32 NewCells = 0;
			for (const FIntPoint& Cell : OverlappedCells)
			{
				FWindwardBuilding Existing;
				if (Simulation->GetBuildingAt(Cell, Existing))
				{
					ShowMessage(TEXT("A road can't go through a building."));
					ResetActiveDrags();
					return;
				}
				NewCells += Simulation->HasRoad(Cell) ? 0 : 1;
			}
			if (Simulation->GetMetrics().Money < NewCells * Simulation->RoadCostPerCell)
			{
				ShowMessage(FString::Printf(TEXT("Not enough money: this road costs %d."), NewCells * Simulation->RoadCostPerCell));
				ResetActiveDrags();
				return;
			}
			const int32 Built = Simulation->AddRoadCells(OverlappedCells, true, false);
			if (Built > 0)
			{
				FloatText(EndCell, FIntPoint(1, 1), 0.6f, FString::Printf(TEXT("-%d coins"), Built * Simulation->RoadCostPerCell), FLinearColor(1.0f, 0.82f, 0.35f));
			}

			// The simulation owns one mesh per road cell (so roads can be bulldozed); the drag preview goes away.
			if (RoadPreviewActor)
			{
				RoadPreviewActor->Destroy();
			}
		}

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

// ============================================================ Windward simulation hooks

AWindwardSimulation* ACityPlayerController::GetSimulation() const
{
	return Simulation.Get();
}

bool ACityPlayerController::IsAreaMode() const
{
	return CurrentMode == EPlacementMode::PowerLine || CurrentMode == EPlacementMode::ZoneHomes
		|| CurrentMode == EPlacementMode::ZoneIndustry || CurrentMode == EPlacementMode::Bulldoze;
}

EWindwardOwner ACityPlayerController::GetBuildOwner() const
{
	return Simulation && Simulation->CanChooseOwner(SelectedBuilding) ? ChosenOwner : EWindwardOwner::Town;
}

void ACityPlayerController::SelectBuildingData(UWindwardBuildingData* Data)
{
	if (Data != SelectedBuilding)
	{
		ChosenOwner = EWindwardOwner::Town;
	}
	SelectedBuilding = Data;
	SelectBuildingMode();
}

void ACityPlayerController::SelectPowerLineMode()
{
	ResetActiveDrags();
	CurrentMode = EPlacementMode::PowerLine;
	ShowMessage(TEXT("Power line: click a start cell, then an end cell."), FColor::White);
}

void ACityPlayerController::SelectHomesZoneMode()
{
	ResetActiveDrags();
	CurrentMode = EPlacementMode::ZoneHomes;
	ShowMessage(TEXT("Homes zone: click two corners. Paints the road-side cells."), FColor::White);
}

void ACityPlayerController::SelectIndustryZoneMode()
{
	ResetActiveDrags();
	CurrentMode = EPlacementMode::ZoneIndustry;
	ShowMessage(TEXT("Industry zone: click two corners. Paints the road-side cells."), FColor::White);
}

void ACityPlayerController::SelectBulldozeMode()
{
	ResetActiveDrags();
	CurrentMode = EPlacementMode::Bulldoze;
	ShowMessage(TEXT("Bulldoze: click two corners (or the same cell twice). Removes buildings, roads, power lines and zones."), FColor::White);
}

void ACityPlayerController::NextBuilding()
{
	if (BuildMenu.Num() == 0)
	{
		return;
	}
	const int32 Current = BuildMenu.IndexOfByKey(SelectedBuilding);
	SelectBuildingData(BuildMenu[(Current + 1) % BuildMenu.Num()]);
}

void ACityPlayerController::PreviousBuilding()
{
	if (BuildMenu.Num() == 0)
	{
		return;
	}
	const int32 Current = BuildMenu.IndexOfByKey(SelectedBuilding);
	SelectBuildingData(BuildMenu[(Current <= 0 ? BuildMenu.Num() : Current) - 1]);
}

void ACityPlayerController::ToggleRotate()
{
	bRotateBuilding = !bRotateBuilding;
}

void ACityPlayerController::TogglePause()
{
	if (Simulation)
	{
		Simulation->SetPaused(!Simulation->IsPaused());
	}
}

void ACityPlayerController::CycleSpeed()
{
	if (Simulation)
	{
		const float S = Simulation->GetSpeed();
		const float Next = (S < 2.0f) ? 4.0f : (S < 6.0f) ? 8.0f : 1.0f;
		Simulation->SetSpeed(Next);
		Simulation->SetPaused(false);
	}
}

void ACityPlayerController::HandleAreaClick(const FIntPoint& ClickedCell)
{
	if (!Simulation || !GridManager)
	{
		ShowMessage(TEXT("Place a WindwardSimulation actor in the level to use this tool."));
		return;
	}
	if (!bIsDraggingArea)
	{
		if (!GridManager->IsCellInBounds(ClickedCell))
		{
			return;
		}
		AreaStartCell = ClickedCell;
		bIsDraggingArea = true;
		return;
	}

	bIsDraggingArea = false;
	const FIntPoint EndCell = GridManager->ClampCellToBounds(ClickedCell);

	if (CurrentMode == EPlacementMode::PowerLine)
	{
		const TArray<FIntPoint> Cells = GridManager->GetCellsOverlappedBySegment(
			GridManager->GridToWorld(AreaStartCell), GridManager->GridToWorld(EndCell), GridManager->TileSize * 0.5f);
		const int32 Built = Simulation->AddPowerLineCells(Cells, true);
		if (Built == 0)
		{
			bool bAnyRoad = false;
			for (const FIntPoint& C : Cells)
			{
				if (Simulation->HasRoad(C))
				{
					bAnyRoad = true;
					break;
				}
			}
			ShowMessage(bAnyRoad
				? TEXT("No power line built. Road cells may already have power lines, or money ran out.")
				: TEXT("Power lines can only be placed on roads."));
		}
		return;
	}

	TArray<FIntPoint> Rect;
	for (int32 Y = FMath::Min(AreaStartCell.Y, EndCell.Y); Y <= FMath::Max(AreaStartCell.Y, EndCell.Y); ++Y)
	{
		for (int32 X = FMath::Min(AreaStartCell.X, EndCell.X); X <= FMath::Max(AreaStartCell.X, EndCell.X); ++X)
		{
			Rect.Add(FIntPoint(X, Y));
		}
	}

	if (CurrentMode == EPlacementMode::ZoneHomes || CurrentMode == EPlacementMode::ZoneIndustry)
	{
		const int32 Painted = Simulation->PaintZone(Rect, CurrentMode == EPlacementMode::ZoneHomes ? EWindwardZone::Homes : EWindwardZone::Industry);
		if (Painted == 0)
		{
			ShowMessage(TEXT("No cells zoned. Zones only stick within 3 cells of a road, on empty ground."));
		}
		return;
	}

	// Bulldoze: buildings, roads (and the zones they held up), power lines and zones.
	TSet<int32> Removed;
	for (const FIntPoint& Cell : Rect)
	{
		FWindwardBuilding B;
		if (Simulation->GetBuildingAt(Cell, B))
		{
			if (!Removed.Contains(B.Id))
			{
				Removed.Add(B.Id);
				const int32 Refund = B.bPlayerBuilt && B.Data ? B.Data->Cost / 2 : 0;
				FText Reason;
				if (Simulation->CanRemoveBuilding(B.Id, Reason) && Simulation->RemoveBuilding(B.Id))
				{
					FloatText(B.Origin, B.Size, 1.2f, Refund > 0 ? FString::Printf(TEXT("Removed  +%d coins"), Refund) : FString(TEXT("Removed")), FLinearColor(1.0f, 0.55f, 0.45f));
				}
				else
				{
					ShowMessage(Reason.ToString());
				}
			}
		}
		else if (Simulation->HasRoad(Cell))
		{
			Simulation->RemoveRoadCell(Cell);
		}
		else
		{
			Simulation->ClearCell(Cell);
		}
	}
}

void ACityPlayerController::ResolveBuildingPlacement(const FIntPoint& Cursor, FIntPoint& OutOrigin, bool& bOutRotated) const
{
	OutOrigin = Cursor;
	bOutRotated = bRotateBuilding;
	if (Simulation && SelectedBuilding && Simulation->bRoadDrivenGrid && SelectedBuilding->bNeedsRoadAccess)
	{
		Simulation->FindRoadSnap(SelectedBuilding, Cursor, bRotateBuilding, OutOrigin, bOutRotated);
	}
}

FIntPoint ACityPlayerController::ConstrainRoadEnd(const FIntPoint& Start, const FIntPoint& End) const
{
	if (!Simulation)
	{
		return End;
	}
	const FIntPoint Delta = End - Start;
	return FMath::Abs(Delta.X) >= FMath::Abs(Delta.Y) ? FIntPoint(End.X, Start.Y) : FIntPoint(Start.X, End.Y);
}

void ACityPlayerController::FloatText(const FIntPoint& Cell, const FIntPoint& Size, float Height, const FString& Text, const FLinearColor& Color) const
{
	AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD());
	if (!Hud || !GridManager)
	{
		return;
	}
	const float Tile = GridManager->TileSize;
	const FVector Center = GridManager->GridToWorld(Cell) + FVector((Size.X - 1) * Tile * 0.5f, (Size.Y - 1) * Tile * 0.5f, Height * Tile);
	Hud->AddWorldText(Center, Text, Color);
}

void ACityPlayerController::WindwardSkip(int32 Months)
{
	if (Simulation)
	{
		SkipPromiseChoice();
		Simulation->AdvanceHours(FMath::Clamp(Months, 1, 60) * Simulation->DaysPerMonth * 24);
		const bool bStopped = Simulation->IsCardOpen();
		UE_LOG(LogTemp, Display, TEXT("WindwardSkip %d: %s month %d"), Months, bStopped ? TEXT("stopped at a card in") : TEXT("now in"), Simulation->GetCurrentLedger().Month);
		ShowMessage(bStopped ? FString(TEXT("Stopped: a card needs your choice."))
			: FString::Printf(TEXT("Skipped %d month%s."), Months, Months == 1 ? TEXT("") : TEXT("s")), FColor::White);
	}
}

void ACityPlayerController::SelectInspectMode()
{
	CancelRoadDrag();
	bIsDraggingArea = false;
	CurrentMode = EPlacementMode::Inspect;
	if (GhostBuildingActor)
	{
		GhostBuildingActor->SetActorHiddenInGame(true);
	}
}

void ACityPlayerController::CycleOverlay()
{
	if (Simulation)
	{
		const uint8 Next = (static_cast<uint8>(Simulation->GetOverlay()) + 1) % (static_cast<uint8>(EWindwardOverlay::Districts) + 1);
		Simulation->SetOverlay(static_cast<EWindwardOverlay>(Next));
	}
}

void ACityPlayerController::ToggleGoalsPanel()
{
	if (AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD()))
	{
		Hud->ToggleGoalsPanel();
	}
}

void ACityPlayerController::ToggleTownHallPanel()
{
	if (AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD()))
	{
		Hud->ToggleTownHallPanel();
	}
}

void ACityPlayerController::ToggleGameUI()
{
	if (AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD()))
	{
		Hud->ToggleUI();
	}
}

void ACityPlayerController::WindwardNewGame()
{
	ResetTown();
	if (AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD()))
	{
		Hud->OpenPromiseChoice();
	}
}

void ACityPlayerController::ResetDemoTown()
{
	ResetTown();
	SkipPromiseChoice();
}

void ACityPlayerController::WindwardPromises(const FString& Ids)
{
	TArray<FString> Parts;
	Ids.ParseIntoArray(Parts, TEXT("+"));
	TArray<FName> Names;
	for (const FString& Part : Parts)
	{
		Names.Add(FName(*Part));
	}
	ResetTown();
	StartTermWith(Names);
}

void ACityPlayerController::StartTermWith(const TArray<FName>& Ids)
{
	if (Simulation)
	{
		Simulation->BeginPromiseChoice();
		for (const FName& Id : Ids)
		{
			Simulation->PickPromise(Id);
		}
		SkipPromiseChoice();
	}
}

void ACityPlayerController::SkipPromiseChoice()
{
	if (!Simulation)
	{
		return;
	}
	AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD());
	if (Hud && Simulation->IsChoosingPromises())
	{
		Hud->bShowTownHallPanel = false;
	}
	Simulation->StartTerm();
}

void ACityPlayerController::ResetTown()
{
	if (!Simulation)
	{
		return;
	}
	ResetActiveDrags();
	SelectedBuildingId = INDEX_NONE;
	ChosenOwner = EWindwardOwner::Town;
	Simulation->ResetToStartingTown();
	ShowMessage(TEXT("New game. The town is back at the start."), FColor(160, 220, 255));
}

void ACityPlayerController::DemoCleanEnergy()
{
	if (!Simulation || !GridManager)
	{
		return;
	}
	SkipPromiseChoice();
	UWindwardBuildingData* WindData = nullptr;
	UWindwardBuildingData* SolarData = nullptr;
	for (UWindwardBuildingData* Data : BuildMenu)
	{
		if (!Data) continue;
		if (!WindData && Data->Role == EWindwardRole::Wind) WindData = Data;
		if (!SolarData && Data->Role == EWindwardRole::Solar) SolarData = Data;
	}

	auto PlaceOnFreeRoadSide = [&](UWindwardBuildingData* Data) -> bool
	{
		if (!Data) return false;
		const int32 MaxX = GridManager->GridSizeX;
		const int32 MaxY = GridManager->GridSizeY;
		for (int32 Y = 0; Y < MaxY; ++Y)
		{
			for (int32 X = 0; X < MaxX; ++X)
			{
				const FIntPoint Cell(X, Y);
				FText Reason;
				if (Simulation->CanPlaceBuilding(Data, Cell, false, Reason, true))
				{
					if (Simulation->PlaceBuilding(Data, Cell, false, false) != INDEX_NONE)
					{
						return true;
					}
				}
			}
		}
		return false;
	};

	int32 WindPlaced = 0;
	for (int32 i = 0; i < 2; ++i)
	{
		if (PlaceOnFreeRoadSide(WindData)) ++WindPlaced;
	}
	const bool bSolarPlaced = PlaceOnFreeRoadSide(SolarData);

	Simulation->ForceCloseCoal();

	ShowMessage(FString::Printf(TEXT("Clean energy demo: +%d Wind, +%d Solar, Coal closed."), WindPlaced, bSolarPlaced ? 1 : 0),
		FColor(120, 240, 160));
}

void ACityPlayerController::ShowMessage(const FString& Text, const FColor& Color) const
{
	if (AWindwardHUD* Hud = Cast<AWindwardHUD>(GetHUD()))
	{
		Hud->PushToast(Text, FLinearColor(Color));
		return;
	}
	UE_LOG(LogTemp, Warning, TEXT("No WindwardHUD to show this message: %s"), *Text);
}

UInstancedStaticMeshComponent* ACityPlayerController::MakeMarkerISM(const TCHAR* Name, UStaticMesh* Mesh, const FLinearColor& Color) const
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(Actor, Name);
	ISM->SetMobility(EComponentMobility::Movable);
	ISM->SetStaticMesh(Mesh);
	ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ISM->SetCastShadow(false);
	Actor->SetRootComponent(ISM);
	ISM->RegisterComponent();
	Actor->AddInstanceComponent(ISM);
	// Flat material: the ghost material isn't flagged for instanced meshes.
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBuilder/Materials/M_WW_Flat.M_WW_Flat"));
	if (!Mat)
	{
		Mat = GhostBuildingMaterial;
	}
	if (UMaterialInstanceDynamic* MID = Mat ? ISM->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat) : nullptr)
	{
		MID->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return ISM;
}

// ============================================================ Plume preview

void ACityPlayerController::UpdatePlumePreview()
{
	if (!bShowPlumePreview || !Simulation || !GridManager || !bHasValidCursorHit || CurrentMode == EPlacementMode::Inspect)
	{
		ClearPlumePreview();
		return;
	}

	// What to preview: the building being placed (if it pollutes), else a polluting building under the cursor.
	TArray<FIntPoint> Cells;
	TArray<float> Values;
	FString Key;
	if (CurrentMode == EPlacementMode::Building && SelectedBuilding && SelectedBuilding->Pollution > 0.0f)
	{
		FIntPoint Origin;
		bool bRotated = bRotateBuilding;
		ResolveBuildingPlacement(HoveredCell, Origin, bRotated);
		Simulation->PreviewPlume(SelectedBuilding, Origin, bRotated, Cells, Values);
		Key = FString::Printf(TEXT("P_%s_%d_%d_%d"), *SelectedBuilding->GetName(), Origin.X, Origin.Y, bRotated ? 1 : 0);
	}
	else
	{
		FWindwardBuilding Hovered;
		if (Simulation->GetBuildingAt(HoveredCell, Hovered) && Hovered.Data && Hovered.Data->Pollution > 0.0f)
		{
			Simulation->PreviewPlumeOfBuilding(Hovered.Id, Cells, Values);
			Key = FString::Printf(TEXT("B_%d_%d"), Hovered.Id, static_cast<int32>(Hovered.CoalStage));
		}
	}
	if (Cells.Num() == 0)
	{
		ClearPlumePreview();
		return;
	}

	// The plume only changes when the target or the month's wind changes.
	const FWindwardMetrics M = Simulation->GetMetrics();
	Key += FString::Printf(TEXT("_%d"), M.MonthsElapsed);
	if (Key == LastPlumeKey)
	{
		return;
	}
	LastPlumeKey = Key;

	if (!PlumeISM)
	{
		EnsureAssetsLoaded();
		PlumeISM = MakeMarkerISM(TEXT("PlumePreview"), RoadMesh, PlumePreviewColor);
		if (!PlumeISM)
		{
			return;
		}
	}

	// One flat square per cell, bigger where more smoke lands.
	PlumeISM->ClearInstances();
	const float Tile = GridManager->TileSize;
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		if (Values[i] < 2.0f)
		{
			continue;
		}
		const float Scale = FMath::Clamp(Values[i] / PlumeFullSizeAt, 0.25f, 0.95f);
		const FVector Loc = GridManager->GridToWorld(Cells[i]) + FVector(0.0f, 0.0f, RoadElevationOffset + 4.0f);
		PlumeISM->AddInstance(FTransform(FRotator::ZeroRotator, Loc, FVector(Tile * Scale / 100.0f, Tile * Scale / 100.0f, 1.0f)), true);
	}
}

void ACityPlayerController::ClearPlumePreview()
{
	if (!LastPlumeKey.IsEmpty() && PlumeISM)
	{
		PlumeISM->ClearInstances();
	}
	LastPlumeKey.Empty();
}

// ============================================================ Console test helpers

void ACityPlayerController::WindwardTestTown()
{
	if (!Simulation)
	{
		Simulation = Cast<AWindwardSimulation>(UGameplayStatics::GetActorOfClass(GetWorld(), AWindwardSimulation::StaticClass()));
	}
	if (!Simulation)
	{
		UE_LOG(LogTemp, Warning, TEXT("WindwardTestTown: no WindwardSimulation in the level."));
		return;
	}
	SkipPromiseChoice();

	// A road north from the town's x = 13 street, with a power line, and zones on both sides.
	TArray<FIntPoint> Road, HomesArea, IndustryArea;
	for (int32 Y = 4; Y <= 9; ++Y)
	{
		Road.Add(FIntPoint(13, Y));
		for (int32 X = 10; X <= 12; ++X) { HomesArea.Add(FIntPoint(X, Y)); }
		for (int32 X = 14; X <= 16; ++X) { IndustryArea.Add(FIntPoint(X, Y)); }
	}
	const int32 Roads = Simulation->AddRoadCells(Road, true, true);
	const int32 Homes = Simulation->PaintZone(HomesArea, EWindwardZone::Homes);
	const int32 Industry = Simulation->PaintZone(IndustryArea, EWindwardZone::Industry);

	// The biggest wind turbine in the build menu, on the first spot that fits along the new road.
	UWindwardBuildingData* Wind = nullptr;
	for (UWindwardBuildingData* D : BuildMenu)
	{
		if (D && D->Role == EWindwardRole::Wind && (!Wind || D->MaxOutputKW > Wind->MaxOutputKW))
		{
			Wind = D;
		}
	}
	int32 WindId = INDEX_NONE;
	for (int32 Y = 2; Y <= 12 && Wind && WindId == INDEX_NONE; ++Y)
	{
		for (int32 X = 17; X <= 24 && WindId == INDEX_NONE; ++X)
		{
			WindId = Simulation->PlaceBuilding(Wind, FIntPoint(X, Y), false, true, true);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("WindwardTestTown: %d road cells, %d homes cells, %d industry cells zoned, wind turbine %s"),
		Roads, Homes, Industry, WindId != INDEX_NONE ? TEXT("placed") : TEXT("not placed"));
}

namespace
{
	enum class EEconAction : uint8
	{
		/**
		 * Put Building on the first free spot whose noise reaches no home, owned and paid for by Owner.
		 * With community shares it first holds a public meeting there if that district's Support is too low.
		 */
		PlaceAwayFromHomes,
		/** Change the power price to Tariff. */
		SetTariff,
		/** Borrow Amount. */
		TakeLoan,
		/** Take the Clean Islands Grant with Promise. */
		ApplyForGrant,
		/** Move the coal plant on to CoalStage. */
		SetCoalStage,
		/** Open the retraining centre. */
		OpenRetraining,
		/** Run an information campaign in every district with homes. A retry leaves out the districts that already had one. */
		RunCampaigns,
		/** Paint an industry zone as big as a factory beside a powered road, on the first free spot whose noise reaches no home. */
		ZoneIndustry,
		/** Buy the flood defences, unless a card already did or the story events are off. */
		BuildDefences
	};

	/** One scripted action, done at the start of Month (1 = the first month). With bRetry it is tried again every month until it works. */
	struct FEconStep
	{
		int32 Month;
		EEconAction Action;
		/** Data Asset name from the build menu. */
		const TCHAR* Building = nullptr;
		EWindwardTariff Tariff = EWindwardTariff::Fair;
		int32 Amount = 0;
		EWindwardGrantPromise Promise = EWindwardGrantPromise::CleanPower;
		EWindwardOwner Owner = EWindwardOwner::Town;
		bool bRetry = false;
		EWindwardCoalStage CoalStage = EWindwardCoalStage::Open;
		/** PlaceAwayFromHomes: not in a district that a promise in the table can protect. */
		bool bKeepOffProtected = false;
	};

	struct FEconPlan
	{
		const TCHAR* Name;
		TArray<FEconStep> Steps;
		/** Coins at the start of this plan. 0 = the simulation's own StartingMoney. */
		int32 StartingMoney = 0;
		/** Election promises, by their Id in the promise table. */
		TArray<FName> Promises;
		/** Button to pick (0 = the first) on the card of these story events. The others get the row's TestButton: the first, or Decline for an investor's offer. */
		TMap<FName, int32> EventChoices;
		/** The others get the last button instead. */
		bool bLastButton = false;
		/** Wind turbines this plan places go through a planning consultation. */
		bool bConsult = false;
	};

	/** The plans WindwardEconTest can run. Add a plan or a step here. */
	const TArray<FEconPlan>& GetEconPlans()
	{
		const FEconStep Borrow{ .Month = 3, .Action = EEconAction::TakeLoan, .Amount = 4000 };
		const FEconStep Turbine{ .Month = 3, .Action = EEconAction::PlaceAwayFromHomes, .Building = TEXT("DA_CommunityWind") };
		const FEconStep DevTurbine{ .Month = 3, .Action = EEconAction::PlaceAwayFromHomes, .Building = TEXT("DA_CommunityWind"), .Owner = EWindwardOwner::Developer };
		const FEconStep BorrowForShares{ .Month = 3, .Action = EEconAction::TakeLoan, .Amount = 1000 };
		const FEconStep SharesTurbine{ .Month = 3, .Action = EEconAction::PlaceAwayFromHomes, .Building = TEXT("DA_CommunityWind"), .Owner = EWindwardOwner::Community, .bRetry = true };
		// The grant needs more Awareness than the town starts with.
		const FEconStep Campaigns{ .Month = 3, .Action = EEconAction::RunCampaigns };
		const FEconStep Grant{ .Month = 6, .Action = EEconAction::ApplyForGrant, .Promise = EWindwardGrantPromise::CleanPower };
		auto Coal = [](int32 Month, EWindwardCoalStage Stage) { return FEconStep{ .Month = Month, .Action = EEconAction::SetCoalStage, .bRetry = true, .CoalStage = Stage }; };
		auto CloseCoalSteps = [&](bool bKeepOffProtected)
		{
			return TArray<FEconStep>{
				{ .Month = 3, .Action = EEconAction::TakeLoan, .Amount = 4000, .bRetry = true },
				{ .Month = 3, .Action = EEconAction::PlaceAwayFromHomes, .Building = TEXT("DA_CommunityWind"), .bRetry = true, .bKeepOffProtected = bKeepOffProtected },
				Campaigns,
				{ .Month = 6, .Action = EEconAction::ApplyForGrant, .Promise = EWindwardGrantPromise::CoalClosed, .bRetry = true },
				{ .Month = 8, .Action = EEconAction::PlaceAwayFromHomes, .Building = TEXT("DA_Battery"), .bRetry = true, .bKeepOffProtected = bKeepOffProtected },
				Coal(8, EWindwardCoalStage::Announced),
				{ .Month = 9, .Action = EEconAction::OpenRetraining, .bRetry = true },
				Coal(14, EWindwardCoalStage::BackupOnly),
				// After the calm spell of months 20 and 21.
				Coal(22, EWindwardCoalStage::Closed),
				Coal(23, EWindwardCoalStage::Repurposed),
				{ .Month = 24, .Action = EEconAction::BuildDefences, .bRetry = true },
			};
		};
		// The balance plans of 2026-12-30: every step is tried again until it works, and turbines stay out of North Ridge.
		auto Retry = [](TArray<FEconStep> Steps)
		{
			for (FEconStep& S : Steps)
			{
				S.bRetry = true;
				S.bKeepOffProtected = true;
			}
			return Steps;
		};
		auto Place = [](int32 Month, const TCHAR* Building, EWindwardOwner Owner = EWindwardOwner::Town)
		{
			return FEconStep{ .Month = Month, .Action = EEconAction::PlaceAwayFromHomes, .Building = Building, .Owner = Owner };
		};
		auto Do = [](int32 Month, EEconAction Action) { return FEconStep{ .Month = Month, .Action = Action }; };
		const TCHAR* Wind = TEXT("DA_CommunityWind");
		const TArray<FName> CoalPromises = { TEXT("CloseCoal"), TEXT("CleanPower"), TEXT("ProtectNorthRidge") };
		TArray<FEconStep> NewIndustry = CloseCoalSteps(true);
		NewIndustry.Append({ Place(24, Wind, EWindwardOwner::Developer), Do(28, EEconAction::ZoneIndustry) });
		const TMap<FName, int32> Defences = { { FName(TEXT("FloodForecast")), 0 } };
		const TMap<FName, int32> NoDefences = { { FName(TEXT("FloodForecast")), 1 } };
		static const TArray<FEconPlan> Plans = {
			// The last button is the one that does nothing, so this plan buys nothing.
			{ .Name = TEXT("Nothing"), .bLastButton = true },
			{ TEXT("WindTest"), {
				{ 1, EEconAction::PlaceAwayFromHomes, TEXT("DA_CommunityWind") },
			}, 6000 },
			{ TEXT("Cheap"), {
				{ 1, EEconAction::SetTariff, nullptr, EWindwardTariff::Cheap },
			} },
			{ TEXT("FullCost"), {
				{ 1, EEconAction::SetTariff, nullptr, EWindwardTariff::FullCost },
			} },
			{ TEXT("OneTurbine"), { Borrow, Turbine }, 0, {}, NoDefences },
			{ TEXT("OneTurbineDefended"), { Borrow, Turbine }, 0, {}, Defences },
			// A petition gets the first button, the public meeting. If that is not possible, the first free one: the smaller design.
			{ .Name = TEXT("Consulted"), .Steps = { Borrow, Turbine }, .EventChoices = Defences, .bConsult = true },
			// Accepts both offers without a check and pushes Skerrowby's turbine through. The plan's own turbine skips consultation.
			{ .Name = TEXT("Investors"), .Steps = { Borrow, Turbine }, .EventChoices = { { FName(TEXT("FloodForecast")), 0 },
				{ FName(TEXT("WrenhallowOffer")), 0 }, { FName(TEXT("SkerrowbyOffer")), 0 }, { FName(TEXT("Petition")), 2 } } },
			{ TEXT("GrantMissed"), { Campaigns, Grant } },
			{ TEXT("GrantKept"), { Borrow, Turbine, Campaigns, Grant } },
			{ TEXT("DevTurbine"), { DevTurbine } },
			{ TEXT("SharesTurbine"), { BorrowForShares, SharesTurbine } },
			{ TEXT("CloseCoal"), CloseCoalSteps(false) },
			{ TEXT("CloseCoalPromises"), CloseCoalSteps(true), 0, CoalPromises },
			{ TEXT("NewIndustry"), Retry(NewIndustry), 0, CoalPromises },
			{ TEXT("Mixed"), Retry({
				Campaigns,
				Grant,
				{ .Month = 7, .Action = EEconAction::TakeLoan, .Amount = 4000 },
				Place(7, Wind, EWindwardOwner::Community),
				Place(12, TEXT("DA_Battery")),
				Do(24, EEconAction::BuildDefences),
				Coal(24, EWindwardCoalStage::Announced),
				Do(25, EEconAction::OpenRetraining),
				Place(26, Wind, EWindwardOwner::Developer),
				Do(30, EEconAction::ZoneIndustry),
				Coal(36, EWindwardCoalStage::Closed),
				Coal(37, EWindwardCoalStage::Repurposed),
			}) },
			{ TEXT("Developer"), Retry({
				Campaigns,
				Place(3, Wind, EWindwardOwner::Developer),
				Grant,
				Place(8, TEXT("DA_Battery")),
				Place(20, Wind, EWindwardOwner::Developer),
				Do(24, EEconAction::BuildDefences),
				Coal(24, EWindwardCoalStage::Announced),
				Do(25, EEconAction::OpenRetraining),
				Coal(36, EWindwardCoalStage::Closed),
				Coal(37, EWindwardCoalStage::Repurposed),
			}) },
		};
		return Plans;
	}

	/** True if a home would stand within Radius cells of this footprint. */
	bool IsHomeWithin(const AWindwardSimulation& Sim, const FIntPoint& Origin, const FIntPoint& Size, int32 Radius)
	{
		for (const FWindwardBuilding& B : Sim.GetAllBuildings())
		{
			if (!B.Data || B.Data->Role != EWindwardRole::Home)
			{
				continue;
			}
			const int32 GapX = FMath::Max(B.Origin.X - (Origin.X + Size.X - 1), Origin.X - (B.Origin.X + B.Size.X - 1));
			const int32 GapY = FMath::Max(B.Origin.Y - (Origin.Y + Size.Y - 1), Origin.Y - (B.Origin.Y + B.Size.Y - 1));
			if (FMath::Max(GapX, GapY) <= Radius)
			{
				return true;
			}
		}
		return false;
	}

	/** True if a powered road runs along a whole side of this footprint, so every cell of it can be zoned. */
	bool HasPoweredRoadBeside(const AWindwardSimulation& Sim, const FIntPoint& Origin, const FIntPoint& Size)
	{
		auto AllPowered = [&Sim](const FIntPoint& Start, const FIntPoint& Step, int32 Count)
		{
			for (int32 i = 0; i < Count; ++i)
			{
				const FIntPoint C = Start + Step * i;
				if (!Sim.HasRoad(C) || !Sim.IsCellPowered(C)) return false;
			}
			return true;
		};
		return AllPowered(Origin + FIntPoint(0, -1), FIntPoint(1, 0), Size.X) || AllPowered(Origin + FIntPoint(0, Size.Y), FIntPoint(1, 0), Size.X)
			|| AllPowered(Origin + FIntPoint(-1, 0), FIntPoint(0, 1), Size.Y) || AllPowered(Origin + FIntPoint(Size.X, 0), FIntPoint(0, 1), Size.Y);
	}

	bool IsInProtectableDistrict(const AWindwardSimulation& Sim, const FIntPoint& Origin)
	{
		return Sim.PromiseTable.ContainsByPredicate([District = Sim.GetDistrictAt(Origin)](const FWindwardPromiseInfo& P)
		{
			return P.Rule == EWindwardPromiseRule::ProtectDistrict && P.District == District;
		});
	}

	/** Does the step in this month. False if it did not work; the log says why. */
	bool RunEconStep(AWindwardSimulation& Sim, const FEconStep& Step, int32 Month, const TArray<TObjectPtr<UWindwardBuildingData>>& BuildMenu, const FIntPoint& GridSize)
	{
		auto LogFailure = [&Step, Month](const FString& What)
		{
			if (Step.bRetry)
			{
				UE_LOG(LogTemp, Display, TEXT("WindwardEconTest: month %d, %s (tries again next month)"), Month, *What);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("WindwardEconTest: month %d, %s"), Month, *What);
			}
		};
		if (Step.Action == EEconAction::SetTariff)
		{
			Sim.SetTariff(Step.Tariff);
			return true;
		}
		if (Step.Action == EEconAction::TakeLoan || Step.Action == EEconAction::ApplyForGrant)
		{
			const bool bLoan = Step.Action == EEconAction::TakeLoan;
			FText Why;
			if (bLoan ? Sim.CanTakeLoan(Step.Amount, Why) : Sim.CanApplyForGrant(Step.Promise, Why))
			{
				return bLoan ? Sim.TakeLoan(Step.Amount) : Sim.ApplyForGrant(Step.Promise);
			}
			LogFailure(FString::Printf(TEXT("no %s: %s"), bLoan ? TEXT("loan") : TEXT("grant"), *Why.ToString()));
			return false;
		}
		if (Step.Action == EEconAction::SetCoalStage || Step.Action == EEconAction::OpenRetraining)
		{
			const TArray<FWindwardBuilding> All = Sim.GetAllBuildings();
			const FWindwardBuilding* Plant = All.FindByPredicate([](const FWindwardBuilding& B) { return B.Data && B.Data->Role == EWindwardRole::CoalPlant; });
			const int32 PlantId = Plant ? Plant->Id : INDEX_NONE;
			const bool bStage = Step.Action == EEconAction::SetCoalStage;
			if (bStage ? Sim.SetCoalStage(PlantId, Step.CoalStage) : Sim.OpenRetraining())
			{
				return true;
			}
			FText Why;
			bStage ? Sim.CanSetCoalStage(PlantId, Step.CoalStage, Why) : Sim.CanOpenRetraining(Why);
			LogFailure(FString::Printf(TEXT("no %s: %s"), bStage ? TEXT("coal stage") : TEXT("retraining"), *Why.ToString()));
			return false;
		}
		if (Step.Action == EEconAction::BuildDefences)
		{
			FText Why;
			if (!Sim.bStoryEvents || Sim.AreDefencesBought() || (Sim.CanBuildDefences(Why) && Sim.BuildDefences()))
			{
				return true;
			}
			LogFailure(FString::Printf(TEXT("no defences: %s"), *Why.ToString()));
			return false;
		}
		if (Step.Action == EEconAction::RunCampaigns)
		{
			bool bAll = true;
			for (int32 i = 0; i < Sim.GetDistrictStates().Num(); ++i)
			{
				FText Why;
				const FWindwardDistrict& D = Sim.GetDistrictStates()[i];
				if (D.Homes > 0 && D.LastCampaignMonth < Step.Month && !(Sim.CanRunCampaign(i, Why) && Sim.RunCampaign(i)))
				{
					LogFailure(FString::Printf(TEXT("no campaign in %s: %s"), *Sim.Districts[i].Name.ToString(), *Why.ToString()));
					bAll = false;
				}
			}
			return bAll;
		}
		if (Step.Action == EEconAction::ZoneIndustry)
		{
			UWindwardBuildingData* Factory = Sim.GrowFactory;
			for (int32 Y = 0; Y < GridSize.Y && Factory; ++Y)
			{
				for (int32 X = 0; X < GridSize.X; ++X)
				{
					const FIntPoint Spot(X, Y), Size = Factory->Footprint;
					FText Why;
					if (!Sim.CanPlaceBuilding(Factory, Spot, false, Why, true) || !HasPoweredRoadBeside(Sim, Spot, Size) || IsHomeWithin(Sim, Spot, Size, Factory->NoiseRadius))
					{
						continue;
					}
					TArray<FIntPoint> Cells;
					for (int32 i = 0; i < Size.X * Size.Y; ++i)
					{
						Cells.Add(Spot + FIntPoint(i % Size.X, i / Size.X));
					}
					const int32 Painted = Sim.PaintZone(Cells, EWindwardZone::Industry);
					UE_LOG(LogTemp, Display, TEXT("WindwardEconTest: month %d, industry zone of %d cells at (%d,%d)"), Month, Painted, X, Y);
					return Painted == Cells.Num();
				}
			}
			LogFailure(TEXT("no room for an industry zone"));
			return false;
		}
		const TObjectPtr<UWindwardBuildingData>* Found = BuildMenu.FindByPredicate(
			[&Step](const TObjectPtr<UWindwardBuildingData>& D) { return D && D->GetName() == Step.Building; });
		if (!Found)
		{
			UE_LOG(LogTemp, Error, TEXT("WindwardEconTest: %s is not in the build menu."), Step.Building);
			return false;
		}
		UWindwardBuildingData* Data = *Found;
		FText Reason;
		switch (Step.Action)
		{
		case EEconAction::PlaceAwayFromHomes:
		{
			// The spot does not depend on money or Support, so every plan with this building uses the same one.
			FIntPoint Spot(INDEX_NONE, INDEX_NONE);
			for (int32 Y = 0; Y < GridSize.Y && Spot.X == INDEX_NONE; ++Y)
			{
				for (int32 X = 0; X < GridSize.X && Spot.X == INDEX_NONE; ++X)
				{
					const FIntPoint Cell(X, Y);
					if (Sim.CanPlaceBuilding(Data, Cell, false, Reason, true, Step.Owner) && !IsHomeWithin(Sim, Cell, Data->Footprint, Data->NoiseRadius)
						&& !(Step.bKeepOffProtected && IsInProtectableDistrict(Sim, Cell)))
					{
						Spot = Cell;
					}
				}
			}
			if (Spot.X == INDEX_NONE)
			{
				Reason = FText::FromString(TEXT("No free spot."));
				break;
			}
			const int32 District = Sim.GetDistrictAt(Spot);
			if (Step.Owner == EWindwardOwner::Community && Sim.GetDistrictStates().IsValidIndex(District)
				&& Sim.GetDistrictStates()[District].Support <= Sim.SharesMinSupport)
			{
				Sim.HoldMeeting(District);
			}
			if (Sim.CanPlaceBuilding(Data, Spot, false, Reason, false, Step.Owner)
				&& Sim.PlaceBuilding(Data, Spot, false, true, true, Step.Owner) != INDEX_NONE)
			{
				UE_LOG(LogTemp, Display, TEXT("WindwardEconTest: month %d, placed %s at (%d,%d)"), Month, Step.Building, Spot.X, Spot.Y);
				return true;
			}
			break;
		}
		default:
			break;
		}
		LogFailure(FString::Printf(TEXT("could not place %s: %s"), Step.Building, *Reason.ToString()));
		return false;
	}

	const TCHAR* EconWindName(EWindwardWind Wind)
	{
		return Wind == EWindwardWind::Calm ? TEXT("Calm") : Wind == EWindwardWind::Medium ? TEXT("Medium") : TEXT("Strong");
	}
}

void ACityPlayerController::WindwardEconTest(const FString& Plan, int32 Seed, const FString& Option)
{
	const bool bNoEvents = Option.TrimStartAndEnd().Equals(TEXT("NoEvents"), ESearchCase::IgnoreCase);
	if (!bNoEvents && !Option.TrimStartAndEnd().IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("WindwardEconTest: unknown option '%s'. Only NoEvents works."), *Option);
		return;
	}
	const FEconPlan* Found = GetEconPlans().FindByPredicate([&Plan](const FEconPlan& P) { return Plan.Equals(P.Name, ESearchCase::IgnoreCase); });
	if (!Found || !Simulation || !GridManager)
	{
		FString Names;
		for (const FEconPlan& P : GetEconPlans())
		{
			Names += FString::Printf(TEXT(" %s"), P.Name);
		}
		UE_LOG(LogTemp, Error, TEXT("WindwardEconTest: cannot run plan '%s'. Plans:%s. Needs a level with a simulation and a grid."), *Plan, *Names);
		return;
	}

	if (Seed > 0)
	{
		Simulation->RandomSeed = Seed;
	}
	// Only this run starts with the plan's money; later resets use the normal amount again.
	const int32 NormalStartingMoney = Simulation->StartingMoney;
	if (Found->StartingMoney > 0)
	{
		Simulation->StartingMoney = Found->StartingMoney;
	}
	const TGuardValue<bool> EventsInThisRun(Simulation->bStoryEvents, Simulation->bStoryEvents && !bNoEvents);
	const TGuardValue<bool> Consult(Simulation->bConsultations, Found->bConsult);
	const TGuardValue<bool> Test(Simulation->bTestCommandRuns, true);
	ResetTown();
	Simulation->StartingMoney = NormalStartingMoney;
	StartTermWith(Found->Promises);
	Simulation->SetEventChoices(Found->EventChoices, Found->bLastButton);

	const FIntPoint GridSize(GridManager->GridSizeX, GridManager->GridSizeY);
	FString Csv = TEXT("Month,Wind,Money,Net,CleanPercent,CO2Total,DemandMWh,CoalMWh,CleanMWh,Happiness,Workers,Employed,People,BlackoutHours,SoldMWh,LoanOwed,EnergyPoorPercent,AverageBillPercent,JobsFossil,JobsIndustry,JobsConstruction,JobsCleanOps,JobsServices,Retrained,Support,Awareness,Approval,Opposition,GreenTide,SDG7,SDG9,SDG11,SDG13,Quotient,LowestMoney\n");
	FString LedgerCsv = TEXT("Month,Key,Amount,OneOff\n");
	int32 Rows = 0;
	TArray<FEconStep> StepsLeft = Found->Steps;
	int32 FailedSteps = 0;
	while (true)
	{
		const int32 Month = Rows + 1;
		// Lowest coins in this month: after the cards that opened it, after each step and at its end.
		int32 LowestMoney = Simulation->GetMetrics().Money;
		for (int32 i = 0; i < StepsLeft.Num();)
		{
			const FEconStep Step = StepsLeft[i];
			if (Step.Month > Month)
			{
				++i;
				continue;
			}
			const bool bWorked = RunEconStep(*Simulation, Step, Month, BuildMenu, GridSize);
			LowestMoney = FMath::Min(LowestMoney, Simulation->GetMetrics().Money);
			if (bWorked && Step.bRetry)
			{
				UE_LOG(LogTemp, Display, TEXT("WindwardEconTest: month %d, step %d planned for month %d done"), Month, static_cast<int32>(Step.Action), Step.Month);
			}
			if (!bWorked && Step.bRetry)
			{
				++i;
				continue;
			}
			FailedSteps += bWorked ? 0 : 1;
			StepsLeft.RemoveAt(i);
		}
		if (!Simulation->AdvanceToMonthEnd())
		{
			break;
		}
		const FWindwardMonthReport R = Simulation->GetLastMonthReport();
		const FWindwardScores Scores = Simulation->GetScores();
		Csv += FString::Printf(TEXT("%d,%s,%d,%d,%.1f,%.2f,%.2f,%.2f,%.2f,%.1f,%d,%d,%d,%d,%.2f,%.2f,%.1f,%.2f,%d,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%d\n"), R.Month, EconWindName(R.Wind), R.Money, R.Net,
			R.CleanPercent, R.CO2TotalTonnes, R.DemandMWh, R.CoalMWh, R.CleanMWh, R.Happiness, R.Workers, R.Employed, R.People, R.BlackoutHours, R.SoldMWh, R.LoanOwed, R.EnergyPoorPercent, R.AverageBillPercent,
			R.Jobs.Fossil, R.Jobs.Industry, R.Jobs.Construction, R.Jobs.CleanOperations, R.Jobs.Services, R.Retrained, R.Support, R.Awareness, R.Approval, R.Opposition, R.GreenTide,
			Scores.GetGoal(7), Scores.GetGoal(9), Scores.GetGoal(11), Scores.GetGoal(13), Scores.Quotient, FMath::Min(LowestMoney, R.Money));
		const FWindwardLedger Ledger = Simulation->GetLastLedger();
		for (const FWindwardLedgerLine& L : Ledger.Lines)
		{
			LedgerCsv += FString::Printf(TEXT("%d,%s,%d,%d\n"), Ledger.Month, *L.Key.ToString(), L.Amount, L.bOneOff ? 1 : 0);
		}
		++Rows;
	}

	// Steps that never worked.
	FailedSteps += StepsLeft.Num();

	const FString BasePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("EconTest")
		/ FString::Printf(TEXT("%s_%d%s"), Found->Name, Simulation->RandomSeed, bNoEvents ? TEXT("_NoEvents") : TEXT("")));
	const FString File = BasePath + TEXT(".csv");
	const FString LedgerFile = BasePath + TEXT("_ledger.csv");
	const TPair<const FString*, const FString*> Outputs[] = { { &File, &Csv }, { &LedgerFile, &LedgerCsv } };
	for (const TPair<const FString*, const FString*>& Out : Outputs)
	{
		if (!FFileHelper::SaveStringToFile(*Out.Value, **Out.Key, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogTemp, Error, TEXT("WindwardEconTest: could not write %s (is it open in another program?)"), **Out.Key);
			return;
		}
	}
	const FWindwardMonthReport Last = Simulation->GetLastMonthReport();
	UE_LOG(LogTemp, Display, TEXT("WindwardEconTest: %s seed %d%s | %d months | %s, approval %.1f, Quotient %.1f | money %d | CO2 %.0f t | %d failed actions | %s"),
		Found->Name, Simulation->RandomSeed, bNoEvents ? TEXT(" NoEvents") : TEXT(""), Rows, Simulation->GetGameResult().bWon ? TEXT("won") : TEXT("not won"), Last.Approval, Simulation->GetScores().Quotient,
		Last.Money, Last.CO2TotalTonnes, FailedSteps, *File);
}

void ACityPlayerController::WindwardEvent(FName Id, int32 Month)
{
	const bool bFound = Simulation && Simulation->SetEventMonth(Id, Month);
	UE_LOG(LogTemp, Display, TEXT("WindwardEvent: %s"), !bFound ? TEXT("no such event") : *FString::Printf(TEXT("%s %s"), *Id.ToString(), Month > 0 ? *FString::Printf(TEXT("in month %d"), Month) : TEXT("off")));
}

void ACityPlayerController::WindwardPlace(const FString& Building, int32 X, int32 Y, const FString& ForOwner)
{
	const TObjectPtr<UWindwardBuildingData>* Data = BuildMenu.FindByPredicate([&Building](const TObjectPtr<UWindwardBuildingData>& D) { return D && D->GetName() == Building; });
	const int64 OwnerValue = StaticEnum<EWindwardOwner>()->GetValueByNameString(ForOwner);
	if (!Simulation || !Data || OwnerValue == INDEX_NONE)
	{
		UE_LOG(LogTemp, Error, TEXT("WindwardPlace: needs a building from the build menu and Town, Community or Developer."));
		return;
	}
	SkipPromiseChoice();
	const EWindwardOwner BuildOwner = static_cast<EWindwardOwner>(OwnerValue);
	FText Why;
	const bool bCan = Simulation->CanPlaceBuilding(*Data, FIntPoint(X, Y), false, Why, false, BuildOwner);
	const int32 Id = bCan ? Simulation->PlaceBuilding(*Data, FIntPoint(X, Y), false, true, true, BuildOwner) : INDEX_NONE;
	UE_LOG(LogTemp, Display, TEXT("WindwardPlace: %s at (%d,%d): %s"), *Building, X, Y, bCan ? *FString::Printf(TEXT("id %d, money %d"), Id, Simulation->GetMetrics().Money) : *Why.ToString());
}

void ACityPlayerController::WindwardWithdraw(int32 BuildingId)
{
	if (Simulation)
	{
		FText Why;
		Simulation->CanWithdrawProject(BuildingId, Why);
		const bool bDone = Simulation->WithdrawProject(BuildingId);
		UE_LOG(LogTemp, Display, TEXT("WindwardWithdraw: %s, money %d"), bDone ? TEXT("done") : *Why.ToString(), Simulation->GetMetrics().Money);
	}
}

void ACityPlayerController::WindwardPick(int32 Button)
{
	const FWindwardStoryEvent* Card = Simulation ? Simulation->GetOpenEvent() : nullptr;
	if (!Card)
	{
		UE_LOG(LogTemp, Display, TEXT("WindwardPick: no card is open."));
		return;
	}
	const FString Id = Card->Id.ToString();
	const FString Text = Simulation->GetOpenCardText().ToString() + TEXT(" ") + Simulation->GetOpenCardWarning().ToString();
	FText Why;
	Simulation->CanPickEventButton(Button - 1, Why);
	const bool bDone = Simulation->PickEventButton(Button - 1);
	UE_LOG(LogTemp, Display, TEXT("WindwardPick: %s, button %d %s | card: %s"), *Id, Button, bDone ? TEXT("picked") : *FString::Printf(TEXT("blocked: %s"), *Why.ToString()), *Text);
}

void ACityPlayerController::WindwardTerrainSample(int32 OriginX, int32 OriginY)
{
	if (!Simulation)
	{
		Simulation = Cast<AWindwardSimulation>(UGameplayStatics::GetActorOfClass(GetWorld(), AWindwardSimulation::StaticClass()));
	}
	if (!Simulation)
	{
		return;
	}
	// Temporarily switch noise terrain on so the sample shows what an infinite, generated map would look like.
	const bool bWasOn = Simulation->bUseNoiseTerrain;
	Simulation->bUseNoiseTerrain = true;
	int32 Counts[3] = { 0, 0, 0 };
	for (int32 Y = OriginY; Y < OriginY + 40; ++Y)
	{
		FString Row;
		for (int32 X = OriginX; X < OriginX + 120; ++X)
		{
			const EWindwardTerrain T = Simulation->GetTerrainAt(FIntPoint(X, Y));
			++Counts[static_cast<int32>(T)];
			Row.AppendChar(T == EWindwardTerrain::Water ? TEXT('~') : T == EWindwardTerrain::Hill ? TEXT('^') : TEXT('.'));
		}
		UE_LOG(LogTemp, Display, TEXT("Terrain %5d | %s"), Y, *Row);
	}
	Simulation->bUseNoiseTerrain = bWasOn;
	UE_LOG(LogTemp, Display, TEXT("Terrain sample: land %d, water %d, hills %d"), Counts[0], Counts[1], Counts[2]);
}
