#include "WindwardCitizens.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GridManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "WindwardBuildingData.h"

namespace
{
	const FIntPoint Dirs[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };
	FLinearColor Srgb(uint8 R, uint8 G, uint8 B) { return FLinearColor::FromSRGBColor(FColor(R, G, B)); }

	bool IsWorkplace(const FWindwardBuilding& B)
	{
		const EWindwardRole R = B.Data ? B.Data->Role : EWindwardRole::Home;
		return R == EWindwardRole::Industry || R == EWindwardRole::Service || R == EWindwardRole::Market || R == EWindwardRole::CoalPlant;
	}
	bool IsLeisure(const FWindwardBuilding& B)
	{
		const EWindwardRole R = B.Data ? B.Data->Role : EWindwardRole::Home;
		return R == EWindwardRole::Park || R == EWindwardRole::Market;
	}
}

UWindwardCitizensComponent::UWindwardCitizensComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

int32 UWindwardCitizensComponent::GetWalkersOnScreen() const
{
	return Agents.FilterByPredicate([](const FAgent& A) { return !A.bCar; }).Num();
}

int32 UWindwardCitizensComponent::GetCarsOnScreen() const
{
	return Agents.FilterByPredicate([](const FAgent& A) { return A.bCar; }).Num();
}

bool UWindwardCitizensComponent::Setup()
{
	if (!Sim)
	{
		Sim = Cast<AWindwardSimulation>(GetOwner());
		if (Sim)
		{
			Sim->OnGameReset.AddUniqueDynamic(this, &UWindwardCitizensComponent::HandleGameReset);
		}
	}
	if (!Grid)
	{
		Grid = Cast<AGridManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AGridManager::StaticClass()));
	}
	if (!Sim || !Grid)
	{
		return false;
	}
	if (Meshes.Num() == 0)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBuilder/Materials/M_WW_Flat.M_WW_Flat"));
		const FLinearColor Colors[10] = {
			Srgb(0xD9, 0x48, 0x48), Srgb(0x3E, 0x7C, 0xD6), Srgb(0x4C, 0xAF, 0x50), Srgb(0xF2, 0xC1, 0x3D),   // shirts
			Srgb(0xE8, 0xB9, 0x8E),                                                                       // heads
			Srgb(0xC6, 0x3B, 0x30), Srgb(0x2F, 0x5F, 0xB3), Srgb(0xEE, 0xEE, 0xEA), Srgb(0xE8, 0xA8, 0x2C),   // cars
			Srgb(0x22, 0x2A, 0x33) };                                                                     // car windows
		for (int32 i = 0; i < 10; ++i)
		{
			UStaticMesh* Mesh = i < 4 ? Cylinder : i == 4 ? Sphere : Cube;
			UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(GetOwner(), *FString::Printf(TEXT("Citizens%d"), i));
			ISM->SetupAttachment(GetOwner()->GetRootComponent());
			ISM->SetUsingAbsoluteLocation(true);
			ISM->SetUsingAbsoluteRotation(true);
			ISM->SetUsingAbsoluteScale(true);
			ISM->SetMobility(EComponentMobility::Movable);
			ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ISM->SetCastShadow(i >= 5);
			ISM->SetStaticMesh(Mesh);
			ISM->RegisterComponent();
			ISM->SetWorldTransform(FTransform::Identity);
			if (Flat)
			{
				if (UMaterialInstanceDynamic* MID = ISM->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Flat))
				{
					MID->SetVectorParameterValue(TEXT("Color"), Colors[i]);
				}
			}
			Meshes.Add(ISM);
		}
	}
	return true;
}

void UWindwardCitizensComponent::HandleGameReset()
{
	Agents.Reset();
	CachedBuildings.Reset();
	Roads.Reset();
	LastRoadCount = -1;
	CacheTimer = 0.0f;
	PopulationTimer = 0.0f;
	Render();
}

void UWindwardCitizensComponent::RefreshRoads()
{
	TArray<FIntPoint> Cells;
	Sim->GetRoadCells(Cells);
	if (Cells.Num() == LastRoadCount)
	{
		return;
	}
	LastRoadCount = Cells.Num();
	Roads = TSet<FIntPoint>(Cells);
	// Paths may cross a removed road: send everyone on a fresh trip.
	for (FAgent& A : Agents)
	{
		for (const FIntPoint& C : A.Path)
		{
			if (!Roads.Contains(C))
			{
				A.bArrived = true;
				A.Wait = 0.0f;
				break;
			}
		}
	}
}

FVector UWindwardCitizensComponent::CellPos(const FIntPoint& Cell) const
{
	return Grid->GridToWorld(Cell);
}

bool UWindwardCitizensComponent::AccessCell(const FWindwardBuilding& B, FIntPoint& Out) const
{
	for (int32 X = B.Origin.X - 1; X <= B.Origin.X + B.Size.X; ++X)
	{
		for (int32 Y = B.Origin.Y - 1; Y <= B.Origin.Y + B.Size.Y; ++Y)
		{
			const bool bEdge = X == B.Origin.X - 1 || X == B.Origin.X + B.Size.X || Y == B.Origin.Y - 1 || Y == B.Origin.Y + B.Size.Y;
			const bool bCorner = (X == B.Origin.X - 1 || X == B.Origin.X + B.Size.X) && (Y == B.Origin.Y - 1 || Y == B.Origin.Y + B.Size.Y);
			if (bEdge && !bCorner && Roads.Contains(FIntPoint(X, Y)))
			{
				Out = FIntPoint(X, Y);
				return true;
			}
		}
	}
	return false;
}

bool UWindwardCitizensComponent::FindPath(const FIntPoint& From, const FIntPoint& To, TArray<FIntPoint>& Out) const
{
	Out.Reset();
	if (!Roads.Contains(From) || !Roads.Contains(To))
	{
		return false;
	}
	TMap<FIntPoint, FIntPoint> Came;
	TArray<FIntPoint> Queue;
	Queue.Add(From);
	Came.Add(From, From);
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const FIntPoint C = Queue[Head];
		if (C == To)
		{
			for (FIntPoint P = To; ; P = Came[P])
			{
				Out.Insert(P, 0);
				if (P == From) break;
			}
			return true;
		}
		for (const FIntPoint& D : Dirs)
		{
			const FIntPoint N = C + D;
			if (Roads.Contains(N) && !Came.Contains(N))
			{
				Came.Add(N, C);
				Queue.Add(N);
			}
		}
	}
	return false;
}

bool UWindwardCitizensComponent::PlanTrip(FAgent& A)
{
	const FWindwardBuilding* Home = CachedBuildings.FindByPredicate([&](const FWindwardBuilding& B) { return B.Id == A.HomeId; });
	const FWindwardBuilding* At = CachedBuildings.FindByPredicate([&](const FWindwardBuilding& B) { return B.Id == A.AtId; });
	if (!Home || !At)
	{
		return false;
	}

	// The daily routine: work by day, home in the evening and at night, now and then the park or market.
	const int32 Hour = Sim->GetMetrics().Hour;
	const bool bAtHome = At->Id == Home->Id;
	const FWindwardBuilding* Target = Home;
	if (bAtHome && Hour >= 6 && Hour < 18)
	{
		TArray<const FWindwardBuilding*> Options;
		const bool bLeisure = FMath::FRand() < (Hour >= 15 ? 0.5f : 0.2f);
		for (const FWindwardBuilding& B : CachedBuildings)
		{
			if (B.Id != Home->Id && (bLeisure ? IsLeisure(B) : IsWorkplace(B)))
			{
				Options.Add(&B);
			}
		}
		if (Options.Num() > 0)
		{
			Target = Options[FMath::RandRange(0, Options.Num() - 1)];
		}
	}
	else if (bAtHome)
	{
		return false;   // evening and night: stay in
	}

	FIntPoint From, To;
	if (!AccessCell(*At, From) || !AccessCell(*Target, To) || !FindPath(From, To, A.Path) || A.Path.Num() < 2)
	{
		return false;
	}
	A.AtId = Target->Id;
	A.Seg = 0;
	A.Along = 0.0f;
	A.bArrived = false;
	return true;
}

bool UWindwardCitizensComponent::SpawnAgent(bool bCar)
{
	TArray<const FWindwardBuilding*> Homes;
	for (const FWindwardBuilding& B : CachedBuildings)
	{
		if (B.Data && B.Data->Role == EWindwardRole::Home && B.bLivedIn)
		{
			Homes.Add(&B);
		}
	}
	if (Homes.Num() == 0)
	{
		return false;
	}
	FAgent A;
	A.bCar = bCar;
	const FWindwardBuilding* Home = Homes[FMath::RandRange(0, Homes.Num() - 1)];
	A.HomeId = A.AtId = Home->Id;
	A.Side = bCar ? 0.17f : (FMath::RandBool() ? 0.4f : -0.4f);
	A.Look = FMath::RandRange(0, 3);
	A.Speed = (bCar ? CarSpeed : WalkSpeed) * FMath::FRandRange(0.85f, 1.15f);
	A.Phase = FMath::FRand() * 10.0f;
	if (!PlanTrip(A))
	{
		return false;
	}
	A.Pos = CellPos(A.Path[0]);
	Agents.Add(A);
	return true;
}

void UWindwardCitizensComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Setup())
	{
		return;
	}
	if (!bShowCitizens)
	{
		Agents.Reset();
		Render();
		return;
	}

	CacheTimer -= DeltaTime;
	if (CacheTimer <= 0.0f)
	{
		CacheTimer = 1.0f;
		CachedBuildings = Sim->GetAllBuildings();
		RefreshRoads();
	}

	// How many people should be out right now: busy in the day, quiet at night.
	PopulationTimer -= DeltaTime;
	if (PopulationTimer <= 0.0f)
	{
		PopulationTimer = 0.25f;
		const FWindwardMetrics& M = Sim->GetMetrics();
		const float Busy = (M.Hour >= 7 && M.Hour < 19) ? 1.0f : (M.Hour >= 19 && M.Hour < 23) ? 0.5f : 0.15f;
		const int32 WantWalkers = FMath::Min(MaxWalkers, FMath::RoundToInt(M.Population / static_cast<float>(ResidentsPerWalker) * Busy));
		const int32 WantCars = FMath::Min(MaxCars, FMath::RoundToInt(M.Employed / static_cast<float>(WorkersPerCar) * Busy));
		const int32 Walkers = GetWalkersOnScreen(), Cars = GetCarsOnScreen();
		// Add a few at a time so people trickle out of their homes.
		for (int32 i = 0; i < 3 && Walkers + i < WantWalkers; ++i) SpawnAgent(false);
		for (int32 i = 0; i < 2 && Cars + i < WantCars; ++i) SpawnAgent(true);
		// Too many: those who have arrived go inside.
		int32 ExtraWalkers = Walkers - WantWalkers, ExtraCars = Cars - WantCars;
		for (int32 i = Agents.Num() - 1; i >= 0 && (ExtraWalkers > 0 || ExtraCars > 0); --i)
		{
			int32& Extra = Agents[i].bCar ? ExtraCars : ExtraWalkers;
			if (Extra > 0 && Agents[i].bArrived)
			{
				Agents.RemoveAtSwap(i);
				--Extra;
			}
		}
	}

	// Move along the path; the clock speed carries over (paused = everyone stops).
	const float Rate = Sim->IsPaused() ? 0.0f : FMath::Clamp(Sim->GetSpeed(), 1.0f, 4.0f);
	const float Tile = Grid->TileSize;
	for (int32 i = Agents.Num() - 1; i >= 0; --i)
	{
		FAgent& A = Agents[i];
		if (A.bArrived)
		{
			A.Wait -= DeltaTime * Rate;
			if (A.Wait <= 0.0f && Rate > 0.0f && !PlanTrip(A))
			{
				Agents.RemoveAtSwap(i);   // went inside
			}
			continue;
		}
		A.Along += A.Speed * DeltaTime * Rate;
		while (A.Along >= 1.0f && A.Seg < A.Path.Num() - 1)
		{
			A.Along -= 1.0f;
			++A.Seg;
		}
		if (A.Seg >= A.Path.Num() - 1)
		{
			A.bArrived = true;
			A.Wait = FMath::FRandRange(1.5f, 4.0f);
			continue;
		}
		const FVector P0 = CellPos(A.Path[A.Seg]);
		const FVector P1 = CellPos(A.Path[A.Seg + 1]);
		const FVector Dir = (P1 - P0).GetSafeNormal();
		const FVector Right(-Dir.Y, Dir.X, 0.0f);
		const FVector Want = FMath::Lerp(P0, P1, A.Along) + Right * A.Side * Tile;
		A.Pos = Rate > 0.0f ? FMath::VInterpTo(A.Pos, Want, DeltaTime, 10.0f) : A.Pos;
		A.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		A.Phase += DeltaTime * Rate * 12.0f;
	}

	Render();
}

void UWindwardCitizensComponent::Render()
{
	TArray<FTransform> Batches[10];
	const float T = Grid ? Grid->TileSize : 200.0f;
	const float Z = Grid ? Grid->GetGroundZ() : 0.0f;
	for (const FAgent& A : Agents)
	{
		if (A.bArrived && !A.bCar)
		{
			continue;   // stepped inside
		}
		const FRotator Rot(0.0f, A.Yaw, 0.0f);
		const FVector Base(A.Pos.X, A.Pos.Y, Z);
		if (A.bCar)
		{
			Batches[5 + A.Look].Add(FTransform(Rot, Base + FVector(0, 0, 0.055f * T), FVector(0.28f, 0.14f, 0.07f) * T / 100.0f));
			Batches[9].Add(FTransform(Rot, Base + Rot.RotateVector(FVector(-0.03f * T, 0, 0)) + FVector(0, 0, 0.11f * T), FVector(0.14f, 0.12f, 0.05f) * T / 100.0f));
		}
		else
		{
			const float Bob = FMath::Abs(FMath::Sin(A.Phase)) * 0.012f * T;
			Batches[A.Look].Add(FTransform(Rot, Base + FVector(0, 0, 0.06f * T + Bob), FVector(0.055f, 0.055f, 0.12f) * T / 100.0f));
			Batches[4].Add(FTransform(Rot, Base + FVector(0, 0, 0.145f * T + Bob), FVector(0.05f) * T / 100.0f));
		}
	}
	for (int32 i = 0; i < Meshes.Num() && i < 10; ++i)
	{
		Meshes[i]->ClearInstances();
		if (Batches[i].Num() > 0)
		{
			Meshes[i]->AddInstances(Batches[i], false, true);
		}
	}
}
