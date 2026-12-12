#include "WindwardSimulation.h"

#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GridManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#define LOCTEXT_NAMESPACE "Windward"

namespace
{
	const FIntPoint GDirs[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };
	const TCHAR* GCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* GPlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* GSolidMaterialPath = TEXT("/Game/CityBuilder/Materials/M_BuildingSolid.M_BuildingSolid");
	const TCHAR* GRoadMaterialPath = TEXT("/Game/CityBuilder/Materials/M_RoadTile.M_RoadTile");

	int32 Stars(float Progress)
	{
		return Progress >= 1.0f ? 3 : Progress >= 0.75f ? 2 : Progress >= 0.5f ? 1 : 0;
	}
}

AWindwardSimulation::AWindwardSimulation()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

template <typename Fn>
void AWindwardSimulation::ForEachInRing(const FWindwardBuilding& B, int32 Radius, Fn&& Callback) const
{
	for (int32 Y = FMath::Max(0, B.Origin.Y - Radius); Y < FMath::Min(Height, B.Origin.Y + B.Size.Y + Radius); ++Y)
	{
		for (int32 X = FMath::Max(0, B.Origin.X - Radius); X < FMath::Min(Width, B.Origin.X + B.Size.X + Radius); ++X)
		{
			const FIntPoint C(X, Y);
			const float D = RingDistance(B, C);
			if (D <= Radius)
			{
				Callback(Idx(C), D);
			}
		}
	}
}

// ============================================================ Setup

void AWindwardSimulation::BeginPlay()
{
	Super::BeginPlay();

	Seed = static_cast<uint32>(FMath::Max(1, RandomSeed));
	Metrics.Money = StartingMoney;
	TotalHours = StartHour;

	// First month's smoke drifts with the prevailing wind at medium strength.
	TodayWindTowardDegrees = PrevailingWindTowardDegrees;
	PlumeDir = FVector2D(FMath::Cos(FMath::DegreesToRadians(PrevailingWindTowardDegrees)), FMath::Sin(FMath::DegreesToRadians(PrevailingWindTowardDegrees)));
	PlumePush = 1.0f;

	InitGrid();
	BuildStartingTown();
	RebuildNetworks();
	RecalculateEnvironment();

	// Market starts in the state that matches the starting town's happiness.
	Metrics.Market = Metrics.Happiness < MarketPartlyOpenAt ? EWindwardMarketState::Empty
		: Metrics.Happiness < MarketBusyAt ? EWindwardMarketState::PartlyOpen : EWindwardMarketState::Busy;
	RecalculateEnvironment();

	// Carbon budget: the starting town's yearly CO2 if coal covers all demand.
	float StartDemandKW = 0.0f;
	bool bHasCoal = false;
	for (const FWindwardBuilding& B : Buildings)
	{
		StartDemandKW += PowerUse(B);
		if (B.Data->Role == EWindwardRole::CoalPlant)
		{
			bHasCoal = true;
			CoalReferenceCO2PerMWh = B.Data->CO2PerMWh > 0.0f ? B.Data->CO2PerMWh : 1.0f;
		}
	}
	BaselineCO2PerYear = bHasCoal ? StartDemandKW * 8760.0f / 1000.0f * CoalReferenceCO2PerMWh : 0.0f;
	LastMonthCO2Rate = BaselineCO2PerYear;
	const int32 Years = FMath::Max(1, EndYear - StartYear + 1);
	Metrics.CarbonBudgetTonnes = CarbonBudgetOverrideTonnes > 0.0f ? CarbonBudgetOverrideTonnes : BaselineCO2PerYear * Years * CarbonBudgetFraction;

	RefreshMetrics();
	UE_LOG(LogTemp, Display, TEXT("Windward started | grid %dx%d | %d buildings | demand %.0f kW | carbon budget %.0f t | happiness %.0f | people %d"),
		Width, Height, Buildings.Num(), StartDemandKW, Metrics.CarbonBudgetTonnes, Metrics.Happiness, Metrics.Population);
	OnHourPassed.Broadcast(Metrics);
}

void AWindwardSimulation::InitGrid()
{
	GridManager = Cast<AGridManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AGridManager::StaticClass()));
	Width = GridManager ? GridManager->GridSizeX : 48;
	Height = GridManager ? GridManager->GridSizeY : 32;
	const int32 N = Width * Height;

	CellBuilding.Init(INDEX_NONE, N);
	RoadLayer.Init(0, N);
	LineLayer.Init(0, N);
	ZoneLayer.Init(0, N);
	NetworkOf.Init(INDEX_NONE, N);
	PollutionLayer.Init(0.0f, N);
	NoiseLayer.Init(0, N);
	ParkRing.Init(0, N);
	MarketRing.Init(0, N);

	if (!GridManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("WindwardSimulation: no GridManager in the level. Using a %dx%d grid with no visuals."), Width, Height);
	}
}

void AWindwardSimulation::BuildStartingTown()
{
	for (const FWindwardRoadSegment& Seg : StartingRoads)
	{
		// Straight segment; if diagonal, go along X first, then Y.
		TArray<FIntPoint> Cells;
		const int32 StepX = Seg.End.X >= Seg.Start.X ? 1 : -1;
		const int32 StepY = Seg.End.Y >= Seg.Start.Y ? 1 : -1;
		for (int32 X = Seg.Start.X; X != Seg.End.X + StepX; X += StepX)
		{
			Cells.Add(FIntPoint(X, Seg.Start.Y));
		}
		for (int32 Y = Seg.Start.Y + StepY; Y != Seg.End.Y + StepY; Y += StepY)
		{
			Cells.Add(FIntPoint(Seg.End.X, Y));
		}
		for (const FIntPoint& C : Cells)
		{
			if (InBounds(C) && !RoadLayer[Idx(C)])
			{
				SpawnRoadVisual(C);
			}
		}
		AddRoadCells(Cells, false, Seg.bWithPowerLine);
	}

	for (const FWindwardStartingBuilding& S : StartingBuildings)
	{
		if (!S.Data)
		{
			continue;
		}
		if (PlaceBuilding(S.Data, S.Origin, S.bRotated, false, S.bLivedIn) == INDEX_NONE)
		{
			UE_LOG(LogTemp, Warning, TEXT("WindwardSimulation: starting building %s at (%d,%d) does not fit."),
				*S.Data->GetName(), S.Origin.X, S.Origin.Y);
		}
	}
}

// ============================================================ Tick

void AWindwardSimulation::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bPaused && !bGameOver && SecondsPerGameHour > 0.0f)
	{
		HourAccumulator += DeltaTime * Speed / SecondsPerGameHour;
		int32 Steps = 0;
		while (HourAccumulator >= 1.0f && Steps < 500 && !bGameOver)
		{
			HourAccumulator -= 1.0f;
			StepHour();
			++Steps;
		}
	}

	if (bEnvironmentDirty)
	{
		RecalculateEnvironment();
		RefreshMetrics();
	}

	if (bDrawDebugLayers)
	{
		DrawDebugLayers();
	}
	if (bShowDebugOnScreen)
	{
		ShowDebugText();
	}
}

void AWindwardSimulation::AdvanceHours(int32 Hours)
{
	for (int32 i = 0; i < Hours && !bGameOver; ++i)
	{
		StepHour();
	}
}

// ============================================================ Building

bool AWindwardSimulation::CanPlaceBuilding(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, FText& OutReason, bool bIgnoreCost) const
{
	if (!Data)
	{
		OutReason = LOCTEXT("NoData", "Pick a building first.");
		return false;
	}

	const FIntPoint Size = bRotated ? FIntPoint(Data->Footprint.Y, Data->Footprint.X) : Data->Footprint;
	for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
	{
		for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
		{
			if (!InBounds(FIntPoint(X, Y)))
			{
				OutReason = LOCTEXT("OffMap", "Off the map.");
				return false;
			}
		}
	}
	for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
	{
		for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
		{
			const FIntPoint C(X, Y);
			const int32 I = Idx(C);
			const bool bGridBlocked = GridManager && !GridManager->IsCellValidAndFree(C);
			if (CellBuilding[I] != INDEX_NONE || RoadLayer[I] || LineLayer[I] || bGridBlocked)
			{
				OutReason = LOCTEXT("Taken", "Space is taken.");
				return false;
			}
		}
	}
	if (Data->bNeedsRoadAccess && !TouchesRoad(Origin, Size))
	{
		OutReason = LOCTEXT("NoRoad", "Front edge must touch a road.");
		return false;
	}
	if (!bIgnoreCost && Metrics.Money < Data->Cost)
	{
		OutReason = LOCTEXT("NoMoney", "Not enough money.");
		return false;
	}

	OutReason = FText::GetEmpty();
	return true;
}

int32 AWindwardSimulation::PlaceBuilding(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, bool bPlayerBuilt, bool bLivedIn)
{
	FText Reason;
	if (!CanPlaceBuilding(Data, Origin, bRotated, Reason, !bPlayerBuilt))
	{
		return INDEX_NONE;
	}

	FWindwardBuilding B;
	B.Id = NextBuildingId++;
	B.Data = Data;
	B.Origin = Origin;
	B.Size = bRotated ? FIntPoint(Data->Footprint.Y, Data->Footprint.X) : Data->Footprint;
	B.bLivedIn = Data->Role != EWindwardRole::Home || bLivedIn;
	B.bPlayerBuilt = bPlayerBuilt;

	if (bPlayerBuilt)
	{
		Metrics.Money -= Data->Cost;
		CO2Committed += Data->EmbodiedCO2Tonnes;
	}

	for (int32 Y = Origin.Y; Y < Origin.Y + B.Size.Y; ++Y)
	{
		for (int32 X = Origin.X; X < Origin.X + B.Size.X; ++X)
		{
			const FIntPoint C(X, Y);
			CellBuilding[Idx(C)] = B.Id;
			ZoneLayer[Idx(C)] = 0;
			if (GridManager)
			{
				GridManager->SetCellOccupied(C, true);
			}
		}
	}

	SpawnVisual(B);
	Buildings.Add(B);
	bNetworkDirty = true;
	bEnvironmentDirty = true;

	if (bPlayerBuilt && Data->Role == EWindwardRole::Wind)
	{
		Say(TEXT("Fisher"), TEXT("The wind has run this island for generations. Good to see it pay the bills too."), TEXT("FirstWind"));

		bool bNearHome = false;
		ForEachInRing(B, Data->NoiseRadius, [&](int32 I, float)
		{
			const FWindwardBuilding* Other = FindBuilding(CellBuilding[I]);
			bNearHome |= Other && Other->Data->Role == EWindwardRole::Home && Other->bLivedIn;
		});
		if (bNearHome && Data->NoisePenalty > 0)
		{
			Say(TEXT("Sceptic"), TEXT("I can hear that thing from my kitchen. Clean air is nice, but put the next one further out."), TEXT("Sceptic"));
		}
	}

	RefreshMetrics();
	return B.Id;
}

bool AWindwardSimulation::RemoveBuilding(int32 BuildingId)
{
	const int32 Index = Buildings.IndexOfByPredicate([BuildingId](const FWindwardBuilding& B) { return B.Id == BuildingId; });
	if (Index == INDEX_NONE || !Buildings[Index].Data->bPlayerCanRemove)
	{
		return false;
	}

	const FWindwardBuilding& B = Buildings[Index];
	if (B.bPlayerBuilt)
	{
		Metrics.Money += B.Data->Cost / 2;
	}
	for (int32 Y = B.Origin.Y; Y < B.Origin.Y + B.Size.Y; ++Y)
	{
		for (int32 X = B.Origin.X; X < B.Origin.X + B.Size.X; ++X)
		{
			CellBuilding[Idx(FIntPoint(X, Y))] = INDEX_NONE;
			if (GridManager)
			{
				GridManager->SetCellOccupied(FIntPoint(X, Y), false);
			}
		}
	}
	if (AActor* Visual = B.Visual.Get())
	{
		Visual->Destroy();
	}
	Buildings.RemoveAt(Index);
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	RefreshMetrics();
	return true;
}

int32 AWindwardSimulation::AddRoadCells(const TArray<FIntPoint>& Cells, bool bChargeCost, bool bWithPowerLine)
{
	int32 Built = 0;
	for (const FIntPoint& C : Cells)
	{
		if (!InBounds(C) || CellBuilding[Idx(C)] != INDEX_NONE)
		{
			continue;
		}
		const int32 I = Idx(C);
		if (!RoadLayer[I])
		{
			if (bChargeCost && !TrySpend(RoadCostPerCell))
			{
				break;
			}
			RoadLayer[I] = 1;
			ZoneLayer[I] = 0;
			++Built;
			if (GridManager)
			{
				GridManager->SetCellOccupied(C, true);
			}
		}
		if (bWithPowerLine)
		{
			LineLayer[I] = 1;
		}
	}
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	RefreshMetrics();
	return Built;
}

int32 AWindwardSimulation::AddPowerLineCells(const TArray<FIntPoint>& Cells, bool bChargeCost)
{
	int32 Built = 0;
	for (const FIntPoint& C : Cells)
	{
		if (!InBounds(C) || CellBuilding[Idx(C)] != INDEX_NONE || LineLayer[Idx(C)])
		{
			continue;
		}
		if (bChargeCost && !TrySpend(PowerLineCostPerCell))
		{
			break;
		}
		LineLayer[Idx(C)] = 1;
		ZoneLayer[Idx(C)] = 0;
		++Built;
		if (GridManager)
		{
			GridManager->SetCellOccupied(C, true);
		}
	}
	bNetworkDirty = true;
	RefreshMetrics();
	return Built;
}

void AWindwardSimulation::ClearCell(FIntPoint Cell)
{
	if (!InBounds(Cell))
	{
		return;
	}
	const int32 I = Idx(Cell);
	if (RoadLayer[I])
	{
		RoadLayer[I] = 0;
	}
	else if (LineLayer[I])
	{
		LineLayer[I] = 0;
	}
	else
	{
		ZoneLayer[I] = 0;
	}
	if (GridManager && CellBuilding[I] == INDEX_NONE)
	{
		GridManager->SetCellOccupied(Cell, RoadLayer[I] || LineLayer[I]);
	}
	bNetworkDirty = true;
	bEnvironmentDirty = true;
}

int32 AWindwardSimulation::PaintZone(const TArray<FIntPoint>& Cells, EWindwardZone Zone)
{
	int32 Painted = 0;
	for (const FIntPoint& C : Cells)
	{
		if (!InBounds(C))
		{
			continue;
		}
		const int32 I = Idx(C);
		const bool bGridBlocked = GridManager && !GridManager->IsCellValidAndFree(C);
		if (CellBuilding[I] != INDEX_NONE || RoadLayer[I] || LineLayer[I] || bGridBlocked)
		{
			continue;
		}
		if (Zone != EWindwardZone::None && !IsNearRoad(C))
		{
			continue;
		}
		ZoneLayer[I] = static_cast<uint8>(Zone);
		++Painted;
	}
	return Painted;
}

// ============================================================ Actions

bool AWindwardSimulation::RepairHome(int32 BuildingId)
{
	FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || B->Data->Role != EWindwardRole::Home || B->bLivedIn || !TrySpend(RepairCost))
	{
		return false;
	}
	B->bLivedIn = true;
	UpdateVisual(*B);
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	return true;
}

bool AWindwardSimulation::InsulateHome(int32 BuildingId)
{
	FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || B->Data->Role != EWindwardRole::Home || !B->bLivedIn || B->bInsulated || !TrySpend(InsulateCost))
	{
		return false;
	}
	B->bInsulated = true;
	bEnvironmentDirty = true;
	Say(TEXT("Pensioner"), TEXT("Warm this winter for once, and the bill's gone down."), TEXT("FirstInsulation"));
	return true;
}

bool AWindwardSimulation::AddRooftopSolar(int32 BuildingId)
{
	FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || B->Data->Role != EWindwardRole::Home || !B->bLivedIn || B->bRooftopSolar || !TrySpend(RooftopSolarCost))
	{
		return false;
	}
	B->bRooftopSolar = true;
	bNetworkDirty = true;
	return true;
}

bool AWindwardSimulation::SetCoalPlantOpen(int32 BuildingId, bool bInOpen)
{
	FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || B->Data->Role != EWindwardRole::CoalPlant || B->bOpen == bInOpen)
	{
		return false;
	}
	if (bInOpen && !TrySpend(ReopenCoalCost))
	{
		return false;
	}
	B->bOpen = bInOpen;
	UpdateVisual(*B);
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	if (!bInOpen)
	{
		Say(TEXT("Technician"), TEXT("Eighty of us lost our jobs at the plant today. If new work comes on clean power, we'll retrain for it."), TEXT("CoalClosed"));
	}
	return true;
}

// ============================================================ Simulation: hour

void AWindwardSimulation::StepHour()
{
	if (bNetworkDirty)
	{
		RebuildNetworks();
	}

	const int32 Hour = static_cast<int32>(TotalHours % 24);
	if (Hour == 0)
	{
		const float R = NextRandom();
		TodayWind = R < CalmDayChance ? EWindwardWind::Calm : R < 1.0f - StrongDayChance ? EWindwardWind::Medium : EWindwardWind::Strong;

		// Today's direction wobbles around the prevailing wind; the month's average sets the smoke plume.
		TodayWindTowardDegrees = PrevailingWindTowardDegrees + (NextRandom() * 2.0f - 1.0f) * DailyWindWobbleDegrees;
		const float Rad = FMath::DegreesToRadians(TodayWindTowardDegrees);
		MonthWindSum += FVector2D(FMath::Cos(Rad), FMath::Sin(Rad));
		MonthWindFactorSum += WindFactor();
		++MonthWindDays;
	}

	const float Sun = IsDaylight(Hour) ? SolarDaylightFactor : 0.0f;
	const float WindF = WindFactor();

	struct FNet
	{
		float Clean = 0.0f;
		float Demand = 0.0f;
		TArray<int32> Sources;
		TArray<int32> Batteries;
		TArray<int32> Consumers;
		int32 Coal = INDEX_NONE;
	};
	TArray<FNet> Nets;
	Nets.SetNum(NetworkHasSource.Num());

	for (int32 i = 0; i < Buildings.Num(); ++i)
	{
		FWindwardBuilding& B = Buildings[i];
		B.bDark = false;
		if (B.NetworkId == INDEX_NONE)
		{
			continue;
		}
		FNet& Net = Nets[B.NetworkId];
		const float Out = OutputNow(B, Sun, WindF);
		if (Out > 0.0f)
		{
			Net.Clean += Out;
			Net.Sources.Add(i);
		}
		if (B.Data->Role == EWindwardRole::Battery)
		{
			Net.Batteries.Add(i);
		}
		if (B.Data->Role == EWindwardRole::CoalPlant && B.bOpen)
		{
			Net.Coal = i;
		}
		const float Use = PowerUse(B);
		if (Use > 0.0f)
		{
			Net.Demand += Use;
			Net.Consumers.Add(i);
		}
	}

	float TotDemand = 0, TotClean = 0, TotBatt = 0, TotCoal = 0, TotShort = 0, TotWaste = 0, BattStored = 0, BattCap = 0;
	bool bAnyBlackout = false;

	for (FNet& Net : Nets)
	{
		const float CleanUsed = FMath::Min(Net.Clean, Net.Demand);
		float Remaining = Net.Demand - CleanUsed;
		float Spare = Net.Clean - CleanUsed;

		// Charge batteries with spare sun and wind.
		for (int32 BI : Net.Batteries)
		{
			FWindwardBuilding& Bat = Buildings[BI];
			const UWindwardBuildingData* D = Bat.Data;
			const float Eff = FMath::Max(D->BatteryEfficiency, 0.01f);
			const float Put = FMath::Min3(Spare, D->BatteryRateKW, (D->BatteryCapacityKWh - Bat.BatteryChargeKWh) / Eff);
			if (Put > 0.0f)
			{
				Bat.BatteryChargeKWh += Put * Eff;
				Spare -= Put;
			}
		}
		TotWaste += FMath::Max(0.0f, Spare);

		// Batteries cover the gap first.
		float FromBatt = 0.0f;
		for (int32 BI : Net.Batteries)
		{
			FWindwardBuilding& Bat = Buildings[BI];
			const float Take = FMath::Min3(Remaining, Bat.Data->BatteryRateKW, Bat.BatteryChargeKWh);
			if (Take > 0.0f)
			{
				Bat.BatteryChargeKWh -= Take;
				Remaining -= Take;
				FromBatt += Take;
			}
			BattStored += Bat.BatteryChargeKWh;
			BattCap += Bat.Data->BatteryCapacityKWh;
		}

		// Coal fills whatever is still missing.
		float FromCoal = 0.0f;
		if (Net.Coal != INDEX_NONE && Remaining > 0.0f)
		{
			const FWindwardBuilding& Coal = Buildings[Net.Coal];
			FromCoal = FMath::Min(Remaining, Coal.Data->MaxOutputKW);
			Remaining -= FromCoal;
			MonthCoalCO2 += FromCoal / 1000.0f * Coal.Data->CO2PerMWh;
		}

		// Blackout: darken consumers furthest from power until demand fits supply.
		float DarkKW = 0.0f;
		if (Remaining > 0.01f)
		{
			Net.Consumers.Sort([this](int32 A, int32 B) { return Buildings[A].DistanceToSource > Buildings[B].DistanceToSource; });
			for (int32 CI : Net.Consumers)
			{
				if (DarkKW >= Remaining - 0.01f)
				{
					break;
				}
				FWindwardBuilding& C = Buildings[CI];
				C.bDark = true;
				++C.BlackoutHoursThisMonth;
				DarkKW += PowerUse(C);
			}
			bAnyBlackout = true;
			TotShort += Remaining;
		}

		// CO2 saved: clean power used instead of coal, shared between the sources.
		if (CleanUsed > 0.0f && Net.Clean > 0.0f)
		{
			for (int32 SI : Net.Sources)
			{
				FWindwardBuilding& Src = Buildings[SI];
				const float Share = OutputNow(Src, Sun, WindF) / Net.Clean;
				Src.CO2SavedTonnes += CleanUsed * Share / 1000.0f * CoalReferenceCO2PerMWh;
			}
		}

		const float Served = FMath::Max(0.0f, Net.Demand - DarkKW);
		MonthUsedKWh += Served;
		MonthCleanKWh += FMath::Min(Served, CleanUsed + FromBatt);
		MonthCoalKWh += FromCoal;

		TotDemand += Net.Demand;
		TotClean += CleanUsed;
		TotBatt += FromBatt;
		TotCoal += FromCoal;
	}

	if (bAnyBlackout)
	{
		++MonthBlackoutHours;
		Say(TEXT("Field note"), TEXT("The sun set and the wind dropped, so the lights went out. A battery stores spare daytime power for nights like this."), TEXT("FirstBlackout"));
	}

	Metrics.DemandKW = TotDemand;
	Metrics.SunAndWindKW = TotClean;
	Metrics.FromBatteriesKW = TotBatt;
	Metrics.FromCoalKW = TotCoal;
	Metrics.ShortfallKW = TotShort;
	Metrics.WastedKW = TotWaste;
	Metrics.BatteryFill = BattCap > 0.0f ? BattStored / BattCap : -1.0f;

	++TotalHours;
	RefreshMetrics();
	OnHourPassed.Broadcast(Metrics);

	if (TotalHours % HoursPerMonth() == 0)
	{
		StepMonth();
	}
}

// ============================================================ Simulation: month

void AWindwardSimulation::StepMonth()
{
	LastMonthCleanPercent = MonthUsedKWh > 0.0f ? MonthCleanKWh / MonthUsedKWh * 100.0f : LastMonthCleanPercent;
	LastMonthCO2Rate = MonthCoalCO2 * 12.0f;
	BlackoutMonths.Add(MonthBlackoutHours > 0);
	if (BlackoutMonths.Num() > 12)
	{
		BlackoutMonths.RemoveAt(0);
	}

	UpdatePlumeFromMonth();
	RecalculateEnvironment();

	// ----- Money -----
	const int32 YearsIn = static_cast<int32>(TotalHours / HoursPerMonth()) / 12;
	const float FuelPrice = CoalFuelCostPerMWh * FMath::Pow(1.0f + FuelPriceRisePerYear, static_cast<float>(YearsIn));
	float Income = static_cast<float>(TaxPerEmployedWorker * Metrics.Employed);
	float Costs = MonthCoalKWh / 1000.0f * FuelPrice;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.Data->MonthlyIncome > 0)
		{
			const float Lost = FMath::Min(1.0f, static_cast<float>(B.BlackoutHoursThisMonth) / HoursPerMonth());
			Income += B.Data->MonthlyIncome * (1.0f - Lost);
		}
		if (B.bPlayerBuilt && B.Data->Cost > 0)
		{
			Costs += B.Data->Cost / UpkeepDivisor;
		}
	}
	if (Metrics.Market != EWindwardMarketState::Empty)
	{
		Income += HomesInMarketRing * MarketIncomePerHomeInRing;
	}
	Metrics.LastMonthNet = FMath::RoundToInt(Income - Costs);
	Metrics.Money += Metrics.LastMonthNet;
	MonthsInDebt = Metrics.Money < 0 ? MonthsInDebt + 1 : 0;

	// ----- Carbon budget -----
	CO2Committed += MonthCoalCO2;

	// ----- Market -----
	const EWindwardMarketState NewMarket = Metrics.Happiness < MarketPartlyOpenAt ? EWindwardMarketState::Empty
		: Metrics.Happiness < MarketBusyAt ? EWindwardMarketState::PartlyOpen : EWindwardMarketState::Busy;
	if (NewMarket == EWindwardMarketState::Busy)
	{
		Say(TEXT("Shop owner"), TEXT("The stalls are full again. People have work, and a reason to come out."), TEXT("MarketBusy"));
	}
	Metrics.Market = NewMarket;

	GrowZones();

	// ----- Reset the month -----
	MonthUsedKWh = MonthCleanKWh = MonthCoalKWh = MonthCoalCO2 = 0.0f;
	MonthBlackoutHours = 0;
	for (FWindwardBuilding& B : Buildings)
	{
		B.BlackoutHoursThisMonth = 0;
	}
	RecalculateEnvironment();

	// Field note once coal smoke has cleared from homes.
	const FWindwardBuilding* Coal = Buildings.FindByPredicate([](const FWindwardBuilding& B) { return B.Data->Role == EWindwardRole::CoalPlant; });
	if (Coal && !Coal->bOpen)
	{
		float Sum = 0.0f;
		int32 Count = 0;
		for (const FWindwardBuilding& B : Buildings)
		{
			if (B.Data->Role == EWindwardRole::Home && B.bLivedIn)
			{
				Sum += PollutionLayer[Idx(B.Origin)];
				++Count;
			}
		}
		if (Count > 0 && Sum / Count < 5.0f)
		{
			Say(TEXT("Field note"), TEXT("Coal smoke was the main cause of the town's bad air. With it gone, homes are healthier and happier."), TEXT("ClearAir"));
		}
	}

	RefreshMetrics();
	{
		int32 G7, G9, G11, G13;
		GetGoalStars(G7, G9, G11, G13);
		UE_LOG(LogTemp, Display, TEXT("Windward %02d/%d | Clean %.0f%% [%d] | Jobs %.0f%% [%d] | Happiness %.0f [%d] | CO2 %.0f of %.0f t [%d] | Money %d (%+d) | People %d | Buildings %d | Blackout months %d | Smoke drift %.0f deg push %.2f"),
			Metrics.Month, Metrics.Year, LastMonthCleanPercent, G7, Metrics.JobsPercent, G9, Metrics.Happiness, G11,
			Metrics.CO2UsedTonnes, Metrics.CarbonBudgetTonnes, G13, Metrics.Money, Metrics.LastMonthNet, Metrics.Population, Buildings.Num(), Metrics.BlackoutMonthsInLastYear, Metrics.SmokeDriftDegrees, Metrics.SmokePush);
	}
	OnMonthPassed.Broadcast(Metrics);
	CheckGameEnd();
}

void AWindwardSimulation::RebuildNetworks()
{
	const int32 N = Width * Height;
	NetworkOf.Init(INDEX_NONE, N);
	NetworkHasSource.Reset();

	int32 NextNet = 0;
	TArray<int32> Stack;
	for (int32 i = 0; i < N; ++i)
	{
		if (NetworkOf[i] != INDEX_NONE || !IsConductor(i))
		{
			continue;
		}
		NetworkOf[i] = NextNet;
		Stack.Reset();
		Stack.Add(i);
		while (Stack.Num() > 0)
		{
			const int32 K = Stack.Pop(EAllowShrinking::No);
			const FIntPoint C(K % Width, K / Width);
			for (const FIntPoint& D : GDirs)
			{
				const FIntPoint NC = C + D;
				if (InBounds(NC))
				{
					const int32 NI = Idx(NC);
					if (NetworkOf[NI] == INDEX_NONE && IsConductor(NI))
					{
						NetworkOf[NI] = NextNet;
						Stack.Add(NI);
					}
				}
			}
		}
		NetworkHasSource.Add(false);
		++NextNet;
	}

	TArray<int32> Dist;
	Dist.Init(MAX_int32, N);
	TArray<int32> Queue;
	for (FWindwardBuilding& B : Buildings)
	{
		B.NetworkId = NetworkOf[Idx(B.Origin)];
		if (B.NetworkId != INDEX_NONE && IsSource(B))
		{
			NetworkHasSource[B.NetworkId] = true;
			for (int32 Y = B.Origin.Y; Y < B.Origin.Y + B.Size.Y; ++Y)
			{
				for (int32 X = B.Origin.X; X < B.Origin.X + B.Size.X; ++X)
				{
					const int32 I = Idx(FIntPoint(X, Y));
					if (Dist[I] != 0)
					{
						Dist[I] = 0;
						Queue.Add(I);
					}
				}
			}
		}
	}
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const int32 K = Queue[Head];
		const FIntPoint C(K % Width, K / Width);
		for (const FIntPoint& D : GDirs)
		{
			const FIntPoint NC = C + D;
			if (InBounds(NC))
			{
				const int32 NI = Idx(NC);
				if (Dist[NI] == MAX_int32 && IsConductor(NI))
				{
					Dist[NI] = Dist[K] + 1;
					Queue.Add(NI);
				}
			}
		}
	}
	for (FWindwardBuilding& B : Buildings)
	{
		B.bConnectedToPower = B.NetworkId != INDEX_NONE && NetworkHasSource[B.NetworkId];
		int32 Best = MAX_int32;
		for (int32 Y = B.Origin.Y; Y < B.Origin.Y + B.Size.Y; ++Y)
		{
			for (int32 X = B.Origin.X; X < B.Origin.X + B.Size.X; ++X)
			{
				Best = FMath::Min(Best, Dist[Idx(FIntPoint(X, Y))]);
			}
		}
		B.DistanceToSource = Best;
	}
	bNetworkDirty = false;
}

void AWindwardSimulation::RecalculateEnvironment()
{
	if (bNetworkDirty)
	{
		RebuildNetworks();
	}

	const int32 N = Width * Height;
	TArray<float> Cleaning;
	Cleaning.Init(0.0f, N);
	PollutionLayer.Init(0.0f, N);
	NoiseLayer.Init(0, N);
	ParkRing.Init(0, N);
	MarketRing.Init(0, N);

	for (const FWindwardBuilding& B : Buildings)
	{
		const UWindwardBuildingData* D = B.Data;
		const bool bActive = D->Role != EWindwardRole::CoalPlant || B.bOpen;
		if (bActive && D->Pollution > 0.0f)
		{
			// Smoke drifts with the wind: it reaches further downwind and less far upwind (an egg-shaped plume).
			float Down, Up, Strength;
			PlumeMultipliers(Down, Up, Strength);
			const float R = static_cast<float>(D->PollutionRadius);
			const int32 Reach = FMath::CeilToInt(R * FMath::Max(Down, 1.0f));
			const FVector2D Perp(-PlumeDir.Y, PlumeDir.X);
			const int32 X1 = B.Origin.X + B.Size.X - 1;
			const int32 Y1 = B.Origin.Y + B.Size.Y - 1;
			for (int32 Y = FMath::Max(0, B.Origin.Y - Reach); Y <= FMath::Min(Height - 1, Y1 + Reach); ++Y)
			{
				for (int32 X = FMath::Max(0, B.Origin.X - Reach); X <= FMath::Min(Width - 1, X1 + Reach); ++X)
				{
					// Offset from the nearest point of the footprint.
					const int32 OffX = X < B.Origin.X ? X - B.Origin.X : X > X1 ? X - X1 : 0;
					const int32 OffY = Y < B.Origin.Y ? Y - B.Origin.Y : Y > Y1 ? Y - Y1 : 0;
					const FVector2D V(static_cast<double>(OffX), static_cast<double>(OffY));
					if (R <= 0.0f)
					{
						if (V.IsNearlyZero())
						{
							PollutionLayer[Idx(FIntPoint(X, Y))] += D->Pollution * Strength;
						}
						continue;
					}
					const float Along = FVector2D::DotProduct(V, PlumeDir);
					const float Across = FVector2D::DotProduct(V, Perp);
					const float AlongReach = R * (Along >= 0.0f ? Down : Up);
					const float Dist = R * FMath::Sqrt(FMath::Square(Along / FMath::Max(AlongReach, 0.01f)) + FMath::Square(Across / R));
					if (Dist <= R)
					{
						PollutionLayer[Idx(FIntPoint(X, Y))] += D->Pollution * Strength * (1.0f - Dist / (R + 1.0f));
					}
				}
			}
		}
		if (bActive && D->NoisePenalty > 0)
		{
			ForEachInRing(B, D->NoiseRadius, [&](int32 I, float) { NoiseLayer[I] = FMath::Max(NoiseLayer[I], D->NoisePenalty); });
		}
		if (D->PollutionCleaning > 0.0f)
		{
			ForEachInRing(B, D->PollutionCleaningRadius, [&](int32 I, float) { Cleaning[I] += D->PollutionCleaning; });
		}
		if (D->HappinessBonus > 0)
		{
			if (D->Role == EWindwardRole::Market && Metrics.Market != EWindwardMarketState::Empty)
			{
				ForEachInRing(B, D->HappinessRadius, [&](int32 I, float) { MarketRing[I] = FMath::Max<uint8>(MarketRing[I], static_cast<uint8>(FMath::Clamp(D->HappinessBonus, 0, 255))); });
			}
			else if (D->Role != EWindwardRole::Market)
			{
				ForEachInRing(B, D->HappinessRadius, [&](int32 I, float) { ParkRing[I] = FMath::Max<uint8>(ParkRing[I], static_cast<uint8>(FMath::Clamp(D->HappinessBonus, 0, 255))); });
			}
		}
	}
	for (int32 i = 0; i < N; ++i)
	{
		PollutionLayer[i] = FMath::Clamp(PollutionLayer[i] - FMath::Min(MaxPollutionCleaningPerCell, Cleaning[i]), 0.0f, 100.0f);
	}

	float HappySum = 0.0f;
	int32 Homes = 0, Population = 0, Jobs = 0;
	HomesInMarketRing = 0;
	for (FWindwardBuilding& B : Buildings)
	{
		const UWindwardBuildingData* D = B.Data;
		if (D->Role == EWindwardRole::Home)
		{
			B.HappinessFactors.Reset();
			if (!B.bLivedIn)
			{
				B.Happiness = 0.0f;
				continue;
			}
			const int32 I = Idx(B.Origin + FIntPoint(B.Size.X / 2, B.Size.Y / 2));
			auto Add = [&B](const FText& Reason, int32 Amount)
			{
				if (Amount != 0)
				{
					FWindwardHappinessFactor F;
					F.Reason = Reason;
					F.Amount = Amount;
					B.HappinessFactors.Add(F);
				}
			};
			Add(LOCTEXT("HStart", "Starting point"), BaseHappiness);
			Add(LOCTEXT("HIns", "Insulated"), B.bInsulated ? InsulatedBonus : 0);
			Add(LOCTEXT("HPark", "Park nearby"), ParkRing[I]);
			Add(LOCTEXT("HMarket", "Market nearby"), MarketRing[I]);
			Add(LOCTEXT("HPoll", "Pollution"), -FMath::RoundToInt(PollutionLayer[I] * PollutionHappinessFactor));
			Add(LOCTEXT("HNoise", "Noise"), -NoiseLayer[I]);
			Add(LOCTEXT("HBlackout", "Blackout this month"), B.BlackoutHoursThisMonth > 0 ? -BlackoutPenalty : 0);

			int32 Total = 0;
			for (const FWindwardHappinessFactor& F : B.HappinessFactors)
			{
				Total += F.Amount;
			}
			B.Happiness = FMath::Clamp(static_cast<float>(Total), 0.0f, 100.0f);
			HappySum += B.Happiness;
			++Homes;
			Population += D->Residents;
			HomesInMarketRing += MarketRing[I] > 0 ? 1 : 0;
		}
		else if (D->Role == EWindwardRole::Industry || (D->Role == EWindwardRole::CoalPlant && B.bOpen))
		{
			Jobs += D->Jobs;
		}
		else if (D->Role == EWindwardRole::Market)
		{
			Jobs += Metrics.Market == EWindwardMarketState::Busy ? D->Jobs : Metrics.Market == EWindwardMarketState::PartlyOpen ? D->Jobs / 3 : 0;
		}
	}

	Metrics.Happiness = Homes > 0 ? HappySum / Homes : static_cast<float>(BaseHappiness);
	Metrics.Population = Population;
	Metrics.Workers = Population / 2;
	Metrics.JobsAvailable = Jobs;
	Metrics.Employed = FMath::Min(Metrics.Workers, Jobs);
	Metrics.JobsPercent = Metrics.Workers > 0 ? 100.0f * Metrics.Employed / Metrics.Workers : 100.0f;
	bEnvironmentDirty = false;
}

void AWindwardSimulation::GrowZones()
{
	const float H = Metrics.Happiness;
	const int32 Target = FMath::FloorToInt(GrowthPerMonthAtHappiness50 * H / 50.0f);
	const bool bWantHomes = Metrics.JobsPercent >= IndustryGrowsBelowJobsPercent || H >= FlatBlocksFromHappiness;
	const bool bWantIndustry = Metrics.JobsPercent < IndustryGrowsBelowJobsPercent;

	int32 Grown = 0;
	for (int32 k = 0; k < Target * 2 && Grown < Target; ++k)
	{
		const EWindwardZone Zone = (bWantIndustry && (!bWantHomes || k % 2 == 0)) ? EWindwardZone::Industry
			: bWantHomes ? EWindwardZone::Homes : EWindwardZone::None;
		if (Zone == EWindwardZone::None)
		{
			break;
		}
		if (GrowOne(Zone) || (Zone == EWindwardZone::Industry && bWantHomes && GrowOne(EWindwardZone::Homes)))
		{
			++Grown;
		}
	}
}

bool AWindwardSimulation::GrowOne(EWindwardZone Zone)
{
	if (bNetworkDirty)
	{
		RebuildNetworks();
	}

	TArray<UWindwardBuildingData*> Options;
	if (Zone == EWindwardZone::Homes)
	{
		if (Metrics.Happiness >= FlatBlocksFromHappiness && GrowFlatBlock) Options.Add(GrowFlatBlock);
		if (GrowHouse) Options.Add(GrowHouse);
	}
	else
	{
		if (GrowFactory) Options.Add(GrowFactory);
		if (GrowWorkshop) Options.Add(GrowWorkshop);
	}

	for (UWindwardBuildingData* Data : Options)
	{
		TArray<FIntPoint> Lots;
		for (int32 Y = 0; Y <= Height - Data->Footprint.Y; ++Y)
		{
			for (int32 X = 0; X <= Width - Data->Footprint.X; ++X)
			{
				const FIntPoint O(X, Y);
				if (LotIsFree(O, Data->Footprint, Zone) && TouchesRoad(O, Data->Footprint) && TouchesPoweredCell(O, Data->Footprint))
				{
					Lots.Add(O);
				}
			}
		}
		if (Lots.Num() == 0)
		{
			continue;
		}
		const FIntPoint Pick = Lots[FMath::Min(Lots.Num() - 1, static_cast<int32>(NextRandom() * Lots.Num()))];
		if (PlaceBuilding(Data, Pick, false, false, true) != INDEX_NONE)
		{
			RebuildNetworks();
			if (Zone == EWindwardZone::Industry)
			{
				Say(TEXT("Student"), TEXT("There's an opening at the new workshop. Maybe I won't have to leave the island."), TEXT("FirstIndustry"));
			}
			return true;
		}
	}
	return false;
}

// ============================================================ Metrics, goals, end

void AWindwardSimulation::RefreshMetrics()
{
	const int64 MonthIndex = TotalHours / HoursPerMonth();
	Metrics.MonthsElapsed = static_cast<int32>(MonthIndex);
	Metrics.Year = StartYear + static_cast<int32>(MonthIndex / 12);
	Metrics.Month = static_cast<int32>(MonthIndex % 12) + 1;
	Metrics.Hour = static_cast<int32>(TotalHours % 24);
	Metrics.Wind = TodayWind;
	Metrics.WindTowardDegrees = FMath::UnwindDegrees(TodayWindTowardDegrees);
	Metrics.SmokeDriftDegrees = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(PlumeDir.Y), static_cast<float>(PlumeDir.X)));
	Metrics.SmokePush = PlumePush;
	Metrics.bDaylight = IsDaylight(Metrics.Hour);

	Metrics.CleanPowerPercent = MonthUsedKWh > 0.0f ? MonthCleanKWh / MonthUsedKWh * 100.0f : LastMonthCleanPercent;
	Metrics.CO2UsedTonnes = CO2Committed + MonthCoalCO2;
	const int32 HoursIntoMonth = static_cast<int32>(TotalHours % HoursPerMonth());
	Metrics.CO2RateTonnesPerYear = HoursIntoMonth > 24 ? MonthCoalCO2 * HoursPerMonth() / HoursIntoMonth * 12.0f : LastMonthCO2Rate;

	int32 BlackoutCount = 0;
	for (bool bB : BlackoutMonths)
	{
		BlackoutCount += bB ? 1 : 0;
	}
	Metrics.BlackoutMonthsInLastYear = BlackoutCount + (MonthBlackoutHours > 0 ? 1 : 0);
}

void AWindwardSimulation::UpdatePlumeFromMonth()
{
	if (MonthWindDays > 0)
	{
		const FVector2D Avg = MonthWindSum / static_cast<double>(MonthWindDays);
		const float Steadiness = FMath::Clamp(static_cast<float>(Avg.Size()), 0.0f, 1.0f);
		if (Avg.SizeSquared() > KINDA_SMALL_NUMBER)
		{
			PlumeDir = Avg.GetSafeNormal();
		}
		const float AvgFactor = MonthWindFactorSum / MonthWindDays;
		PlumePush = FMath::Clamp(Steadiness * AvgFactor / FMath::Max(static_cast<float>(WindFactors.Y), 0.01f), 0.0f, 2.0f);
	}
	MonthWindSum = FVector2D::ZeroVector;
	MonthWindFactorSum = 0.0f;
	MonthWindDays = 0;
	bEnvironmentDirty = true;
}

void AWindwardSimulation::PlumeMultipliers(float& Down, float& Up, float& Strength) const
{
	// Push 0 = calm (round, heavier), 1 = medium (Down x2, Up x0.5), 2 = strong (longer, thinner).
	Down = 1.0f + (DownwindStretch - 1.0f) * PlumePush;
	Up = FMath::Max(0.25f, 1.0f - (1.0f - UpwindShrink) * FMath::Min(PlumePush, 1.0f));
	Strength = 1.0f / FMath::Sqrt(FMath::Max(Down * Up, 0.01f));
	if (PlumePush < 1.0f)
	{
		Strength *= 1.0f + CalmPollutionBoost * (1.0f - PlumePush);
	}
}

void AWindwardSimulation::GetPlumeShape(float& DriftTowardDegrees, float& DownwindReach, float& UpwindReach, float& StrengthMultiplier) const
{
	DriftTowardDegrees = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(PlumeDir.Y), static_cast<float>(PlumeDir.X)));
	PlumeMultipliers(DownwindReach, UpwindReach, StrengthMultiplier);
}

void AWindwardSimulation::GetGoalStars(int32& Goal7, int32& Goal9, int32& Goal11, int32& Goal13) const
{
	const float Clean = FMath::RoundToFloat(Metrics.CleanPowerPercent);
	const float CleanProgress = FMath::Min(Clean / FMath::Max(CleanPowerTarget, 1.0f), 1.0f) * (Metrics.BlackoutMonthsInLastYear > 0 ? 0.99f : 1.0f);
	Goal7 = Stars(CleanProgress);
	Goal9 = Stars(FMath::RoundToFloat(Metrics.JobsPercent) / FMath::Max(JobsTarget, 1.0f));
	Goal11 = Stars(FMath::RoundToFloat(Metrics.Happiness) / FMath::Max(HappinessTarget, 1.0f));

	// Goal 13: projected total by the end of the game vs the budget.
	const float MonthsLeft = FMath::Max(0.0f, static_cast<float>((EndYear - StartYear + 1) * 12 - Metrics.MonthsElapsed));
	const float Projected = Metrics.CO2UsedTonnes + Metrics.CO2RateTonnesPerYear * MonthsLeft / 12.0f;
	const float Ratio = Metrics.CarbonBudgetTonnes > 0.0f ? Projected / Metrics.CarbonBudgetTonnes : 0.0f;
	Goal13 = Ratio <= 1.0f ? 3 : Ratio <= 1.25f ? 2 : Ratio <= 1.5f ? 1 : 0;
}

void AWindwardSimulation::CheckGameEnd()
{
	if (bGameOver)
	{
		return;
	}

	bool bEnd = false;
	bool bWon = false;
	FText Reason;
	if (MonthsInDebt >= LoseAfterMonthsInDebt)
	{
		bEnd = true;
		Reason = LOCTEXT("LoseMoney", "The town ran out of money for a whole year.");
	}
	else if (Metrics.Population > 0 && Metrics.Happiness < LoseBelowHappiness)
	{
		bEnd = true;
		Reason = LOCTEXT("LoseHappy", "Happiness fell below 20, and people left the island.");
	}
	else if (Metrics.MonthsElapsed >= (EndYear - StartYear + 1) * 12)
	{
		int32 G7, G9, G11, G13;
		GetGoalStars(G7, G9, G11, G13);
		bEnd = true;
		bWon = G7 == 3 && G9 == 3 && G11 == 3 && G13 == 3;
		Reason = bWon ? LOCTEXT("Win", "Windward reached all four goals.") : LOCTEXT("Missed", "Windward missed some goals.");
	}

	if (bEnd)
	{
		bGameOver = true;
		bPaused = true;
		OnGameEnded.Broadcast(bWon, Reason);
	}
}

void AWindwardSimulation::Say(const TCHAR* Speaker, const TCHAR* Text, FName OnceFlag)
{
	if (!OnceFlag.IsNone())
	{
		if (SaidFlags.Contains(OnceFlag))
		{
			return;
		}
		SaidFlags.Add(OnceFlag);
	}
	OnMessage.Broadcast(FText::FromString(Speaker), FText::FromString(Text));
	if (bShowDebugOnScreen && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 10.0f, FColor(255, 214, 120), FString::Printf(TEXT("%s: %s"), Speaker, Text));
	}
}

// ============================================================ Queries

bool AWindwardSimulation::GetBuildingAt(FIntPoint Cell, FWindwardBuilding& OutBuilding) const
{
	if (!InBounds(Cell))
	{
		return false;
	}
	const FWindwardBuilding* B = FindBuilding(CellBuilding[Idx(Cell)]);
	if (B)
	{
		OutBuilding = *B;
	}
	return B != nullptr;
}

bool AWindwardSimulation::GetBuildingById(int32 BuildingId, FWindwardBuilding& OutBuilding) const
{
	const FWindwardBuilding* B = FindBuilding(BuildingId);
	if (B)
	{
		OutBuilding = *B;
	}
	return B != nullptr;
}

float AWindwardSimulation::GetPollutionAt(FIntPoint Cell) const { return InBounds(Cell) ? PollutionLayer[Idx(Cell)] : 0.0f; }
int32 AWindwardSimulation::GetNoiseAt(FIntPoint Cell) const { return InBounds(Cell) ? NoiseLayer[Idx(Cell)] : 0; }
EWindwardZone AWindwardSimulation::GetZoneAt(FIntPoint Cell) const { return InBounds(Cell) ? static_cast<EWindwardZone>(ZoneLayer[Idx(Cell)]) : EWindwardZone::None; }
bool AWindwardSimulation::HasRoad(FIntPoint Cell) const { return InBounds(Cell) && RoadLayer[Idx(Cell)]; }
bool AWindwardSimulation::HasPowerLine(FIntPoint Cell) const { return InBounds(Cell) && LineLayer[Idx(Cell)]; }

bool AWindwardSimulation::IsCellPowered(FIntPoint Cell) const
{
	if (!InBounds(Cell))
	{
		return false;
	}
	const int32 Net = NetworkOf[Idx(Cell)];
	return Net != INDEX_NONE && NetworkHasSource.IsValidIndex(Net) && NetworkHasSource[Net];
}

float AWindwardSimulation::GetOutputNowKW(int32 BuildingId) const
{
	const FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B)
	{
		return 0.0f;
	}
	if (B->Data->Role == EWindwardRole::CoalPlant)
	{
		return B->bOpen ? Metrics.FromCoalKW : 0.0f;
	}
	return OutputNow(*B, IsDaylight(Metrics.Hour) ? SolarDaylightFactor : 0.0f, WindFactor());
}

float AWindwardSimulation::GetCarbonPaybackDays(int32 BuildingId) const
{
	const FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || B->Data->EmbodiedCO2Tonnes <= 0.0f)
	{
		return 0.0f;
	}
	const float Left = B->Data->EmbodiedCO2Tonnes - B->CO2SavedTonnes;
	if (Left <= 0.0f)
	{
		return 0.0f;
	}
	float AvgKW = 0.0f;
	if (B->Data->Role == EWindwardRole::Solar)
	{
		AvgKW = B->Data->MaxOutputKW * SolarDaylightFactor * (SunsetHour - SunriseHour) / 24.0f;
	}
	else if (B->Data->Role == EWindwardRole::Wind)
	{
		const float MediumChance = FMath::Max(0.0f, 1.0f - CalmDayChance - StrongDayChance);
		AvgKW = B->Data->MaxOutputKW * (CalmDayChance * WindFactors.X + MediumChance * WindFactors.Y + StrongDayChance * WindFactors.Z);
	}
	const float TonnesPerDay = AvgKW * 24.0f / 1000.0f * CoalReferenceCO2PerMWh;
	return TonnesPerDay > 0.0f ? Left / TonnesPerDay : -1.0f;
}

// ============================================================ Helpers

FWindwardBuilding* AWindwardSimulation::FindBuilding(int32 Id)
{
	return Id == INDEX_NONE ? nullptr : Buildings.FindByPredicate([Id](const FWindwardBuilding& B) { return B.Id == Id; });
}

const FWindwardBuilding* AWindwardSimulation::FindBuilding(int32 Id) const
{
	return Id == INDEX_NONE ? nullptr : Buildings.FindByPredicate([Id](const FWindwardBuilding& B) { return B.Id == Id; });
}

bool AWindwardSimulation::IsSource(const FWindwardBuilding& B) const
{
	switch (B.Data->Role)
	{
	case EWindwardRole::Solar:
	case EWindwardRole::Wind:
	case EWindwardRole::Battery:   return true;
	case EWindwardRole::CoalPlant: return B.bOpen;
	case EWindwardRole::Home:      return B.bRooftopSolar && B.bLivedIn;
	default:                       return false;
	}
}

float AWindwardSimulation::PowerUse(const FWindwardBuilding& B) const
{
	if (B.Data->Role == EWindwardRole::Home)
	{
		return B.bLivedIn ? B.Data->PowerUseKW * (B.bInsulated ? InsulatedPowerMultiplier : 1.0f) : 0.0f;
	}
	return B.Data->PowerUseKW;
}

float AWindwardSimulation::OutputNow(const FWindwardBuilding& B, float SunFactor, float WindF) const
{
	switch (B.Data->Role)
	{
	case EWindwardRole::Solar: return B.Data->MaxOutputKW * SunFactor;
	case EWindwardRole::Wind:  return B.Data->MaxOutputKW * WindF;
	case EWindwardRole::Home:  return (B.bRooftopSolar && B.bLivedIn) ? RooftopSolarKW * SunFactor : 0.0f;
	default:                   return 0.0f;
	}
}

float AWindwardSimulation::WindFactor() const
{
	return TodayWind == EWindwardWind::Calm ? WindFactors.X : TodayWind == EWindwardWind::Medium ? WindFactors.Y : WindFactors.Z;
}

bool AWindwardSimulation::IsConductor(int32 I) const
{
	return CellBuilding[I] != INDEX_NONE || LineLayer[I] || (bRoadsCarryPower && RoadLayer[I]);
}

bool AWindwardSimulation::TouchesRoad(const FIntPoint& Origin, const FIntPoint& Size) const
{
	for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
	{
		for (const int32 Y : { Origin.Y - 1, Origin.Y + Size.Y })
		{
			if (HasRoad(FIntPoint(X, Y))) return true;
		}
	}
	for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
	{
		for (const int32 X : { Origin.X - 1, Origin.X + Size.X })
		{
			if (HasRoad(FIntPoint(X, Y))) return true;
		}
	}
	return false;
}

bool AWindwardSimulation::TouchesPoweredCell(const FIntPoint& Origin, const FIntPoint& Size) const
{
	for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
	{
		for (const int32 Y : { Origin.Y - 1, Origin.Y + Size.Y })
		{
			if (IsCellPowered(FIntPoint(X, Y))) return true;
		}
	}
	for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
	{
		for (const int32 X : { Origin.X - 1, Origin.X + Size.X })
		{
			if (IsCellPowered(FIntPoint(X, Y))) return true;
		}
	}
	return false;
}

bool AWindwardSimulation::IsNearRoad(const FIntPoint& C) const
{
	for (const FIntPoint& D : GDirs)
	{
		for (int32 Step = 1; Step <= ZoneDepth; ++Step)
		{
			if (HasRoad(C + D * Step)) return true;
		}
	}
	return false;
}

bool AWindwardSimulation::LotIsFree(const FIntPoint& Origin, const FIntPoint& Size, EWindwardZone Zone) const
{
	for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
	{
		for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
		{
			const FIntPoint C(X, Y);
			if (!InBounds(C)) return false;
			const int32 I = Idx(C);
			if (ZoneLayer[I] != static_cast<uint8>(Zone) || CellBuilding[I] != INDEX_NONE || RoadLayer[I] || LineLayer[I]) return false;
			if (GridManager && !GridManager->IsCellValidAndFree(C)) return false;
		}
	}
	return true;
}

float AWindwardSimulation::RingDistance(const FWindwardBuilding& B, const FIntPoint& C)
{
	const int32 DX = FMath::Max3(B.Origin.X - C.X, 0, C.X - (B.Origin.X + B.Size.X - 1));
	const int32 DY = FMath::Max3(B.Origin.Y - C.Y, 0, C.Y - (B.Origin.Y + B.Size.Y - 1));
	return FMath::Sqrt(static_cast<float>(DX * DX + DY * DY));
}

float AWindwardSimulation::NextRandom()
{
	Seed = static_cast<uint32>((static_cast<uint64>(Seed) * 16807ull) % 2147483647ull);
	return static_cast<float>(Seed - 1) / 2147483646.0f;
}

bool AWindwardSimulation::TrySpend(int32 Amount)
{
	if (Metrics.Money < Amount)
	{
		return false;
	}
	Metrics.Money -= Amount;
	return true;
}

// ============================================================ Visuals (placeholders until real art)

void AWindwardSimulation::SpawnVisual(FWindwardBuilding& B)
{
	UWorld* World = GetWorld();
	if (!World || !GridManager || !B.Data)
	{
		return;
	}

	const float Tile = GridManager->TileSize;
	const FVector Center = GridManager->GridToWorld(B.Origin) + FVector((B.Size.X - 1) * Tile * 0.5f, (B.Size.Y - 1) * Tile * 0.5f, 0.0f);

	UStaticMesh* Mesh = B.Data->Mesh;
	const bool bPlaceholder = Mesh == nullptr;
	if (bPlaceholder)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, GCubePath);
	}
	if (!Mesh)
	{
		return;
	}

	FTransform Xform;
	if (bPlaceholder)
	{
		const float H = B.Data->PlaceholderHeight * Tile;
		Xform = FTransform(FRotator::ZeroRotator, Center + FVector(0.0f, 0.0f, H * 0.5f),
			FVector(B.Size.X * Tile * 0.9f / 100.0f, B.Size.Y * Tile * 0.9f / 100.0f, H / 100.0f));
	}
	else
	{
		// Art rule from the design doc: pivot at footprint centre, front edge facing +X.
		const bool bRotated = B.Size != B.Data->Footprint;
		Xform = FTransform(FRotator(0.0f, bRotated ? 90.0f : 0.0f, 0.0f), Center, FVector::OneVector);
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xform, Params);
	if (!Actor)
	{
		return;
	}
#if WITH_EDITOR
	Actor->SetActorLabel(FString::Printf(TEXT("WW_%s_%d"), *B.Data->GetName(), B.Id));
#endif

	if (UStaticMeshComponent* MeshComp = Actor->GetStaticMeshComponent())
	{
		MeshComp->SetMobility(EComponentMobility::Movable);
		MeshComp->SetStaticMesh(Mesh);
		MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		MeshComp->SetCollisionObjectType(ECC_WorldDynamic);
		MeshComp->SetCollisionResponseToAllChannels(ECR_Block);
		MeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

		UMaterialInterface* Mat = B.Data->Material ? B.Data->Material.Get() : LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
		if (Mat)
		{
			if (bPlaceholder)
			{
				MeshComp->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat);
			}
			else
			{
				MeshComp->SetMaterial(0, Mat);
			}
		}
	}

	B.Visual = Actor;
	UpdateVisual(B);
}

void AWindwardSimulation::UpdateVisual(const FWindwardBuilding& B)
{
	AStaticMeshActor* Actor = Cast<AStaticMeshActor>(B.Visual.Get());
	if (!Actor || !Actor->GetStaticMeshComponent())
	{
		return;
	}
	UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Actor->GetStaticMeshComponent()->GetMaterial(0));
	if (!MID)
	{
		return;
	}
	const bool bGreyedOut = (B.Data->Role == EWindwardRole::Home && !B.bLivedIn) || (B.Data->Role == EWindwardRole::CoalPlant && !B.bOpen);
	const FLinearColor Color = bGreyedOut ? FLinearColor(0.35f, 0.33f, 0.31f) : B.Data->GetCategoryColor();
	MID->SetVectorParameterValue(TEXT("Color"), Color);
	MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
}

void AWindwardSimulation::SpawnRoadVisual(const FIntPoint& Cell)
{
	UWorld* World = GetWorld();
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, GPlanePath);
	if (!World || !GridManager || !Plane)
	{
		return;
	}
	const float Tile = GridManager->TileSize;
	const FTransform Xform(FRotator::ZeroRotator, GridManager->GridToWorld(Cell) + FVector(0.0f, 0.0f, 2.0f), FVector(Tile / 100.0f, Tile / 100.0f, 1.0f));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AStaticMeshActor* Road = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xform, Params))
	{
		UStaticMeshComponent* MeshComp = Road->GetStaticMeshComponent();
		MeshComp->SetMobility(EComponentMobility::Movable);
		MeshComp->SetStaticMesh(Plane);
		MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		MeshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, GRoadMaterialPath))
		{
			UMaterialInstanceDynamic* MID = MeshComp->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat);
			if (MID)
			{
				MID->SetScalarParameterValue(TEXT("UVTileLength"), 1.0f);
			}
		}
	}
}

void AWindwardSimulation::DrawDebugLayers() const
{
	UWorld* World = GetWorld();
	if (!World || !GridManager)
	{
		return;
	}
	const float Tile = GridManager->TileSize;

	// Wind arrows near the grid corner: white = today's wind, brown = where smoke drifts this month.
	{
		const FVector Corner = GridManager->GridToWorld(FIntPoint(2, 2)) + FVector(0, 0, Tile * 1.5f);
		const float TodayRad = FMath::DegreesToRadians(TodayWindTowardDegrees);
		const FVector TodayDir(FMath::Cos(TodayRad), FMath::Sin(TodayRad), 0.0f);
		DrawDebugDirectionalArrow(World, Corner, Corner + TodayDir * Tile * 3.0f, Tile, FColor::White, false, -1.0f, 0, 6.0f);
		const FVector SmokeDir(PlumeDir.X, PlumeDir.Y, 0.0f);
		const FVector Low = Corner - FVector(0, 0, Tile * 0.6f);
		DrawDebugDirectionalArrow(World, Low, Low + SmokeDir * Tile * (1.5f + 1.5f * PlumePush), Tile * 0.8f, FColor(150, 120, 90), false, -1.0f, 0, 5.0f);
	}

	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const FIntPoint C(X, Y);
			const int32 I = Idx(C);
			const FVector P = GridManager->GridToWorld(C);

			if (ZoneLayer[I] && CellBuilding[I] == INDEX_NONE)
			{
				const FColor ZoneColor = ZoneLayer[I] == static_cast<uint8>(EWindwardZone::Homes) ? FColor(255, 209, 102) : FColor(255, 140, 90);
				DrawDebugBox(World, P + FVector(0, 0, 3), FVector(Tile * 0.45f, Tile * 0.45f, 1.0f), ZoneColor, false, -1.0f, 0, 3.0f);
			}
			if (LineLayer[I])
			{
				const FVector Pole = P + FVector(-Tile * 0.3f, -Tile * 0.3f, 0.0f);
				const FColor LineColor = IsCellPowered(C) ? FColor(90, 220, 120) : FColor(255, 90, 70);
				DrawDebugLine(World, Pole, Pole + FVector(0, 0, Tile * 0.6f), LineColor, false, -1.0f, 0, 3.0f);
				for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(0, 1) })
				{
					if (HasPowerLine(C + D))
					{
						const FVector Next = GridManager->GridToWorld(C + D) + FVector(-Tile * 0.3f, -Tile * 0.3f, Tile * 0.6f);
						DrawDebugLine(World, Pole + FVector(0, 0, Tile * 0.6f), Next, LineColor, false, -1.0f, 0, 2.0f);
					}
				}
			}
			if (PollutionLayer[I] >= 10.0f)
			{
				const uint8 A = static_cast<uint8>(FMath::Clamp(PollutionLayer[I] * 2.5f, 0.0f, 255.0f));
				DrawDebugPoint(World, P + FVector(0, 0, Tile * 1.2f), 4.0f + PollutionLayer[I] * 0.15f, FColor(120, 108, 98, A), false, -1.0f);
			}
		}
	}
}

void AWindwardSimulation::ShowDebugText() const
{
	if (!GEngine)
	{
		return;
	}
	int32 G7, G9, G11, G13;
	GetGoalStars(G7, G9, G11, G13);
	static const TCHAR* WindNames[] = { TEXT("Calm"), TEXT("Medium"), TEXT("Strong") };
	static const TCHAR* MarketNames[] = { TEXT("Empty"), TEXT("Partly open"), TEXT("Busy") };
	const uint64 KeyBase = 0x57570000ull;
	const FWindwardMetrics& M = Metrics;

	const TArray<FString> Lines = {
		FString::Printf(TEXT("WINDWARD  %02d/%d  %02d:00  %s wind toward %.0f deg (smoke drifts %.0f deg, push %.1f)  %s  x%.0f%s"), M.Month, M.Year, M.Hour, WindNames[static_cast<int32>(M.Wind)],
			M.WindTowardDegrees, M.SmokeDriftDegrees, M.SmokePush, M.bDaylight ? TEXT("day") : TEXT("night"), Speed, bPaused ? TEXT(" PAUSED") : TEXT("")),
		FString::Printf(TEXT("Goal 7  Clean Power %.0f%% (target %.0f%%)  blackout months %d  [%d/3]"), M.CleanPowerPercent, CleanPowerTarget, M.BlackoutMonthsInLastYear, G7),
		FString::Printf(TEXT("Goal 9  Jobs %.0f%% (%d of %d workers, target %.0f%%)  [%d/3]"), M.JobsPercent, M.Employed, M.Workers, JobsTarget, G9),
		FString::Printf(TEXT("Goal 11 Happiness %.0f (target %.0f)  market %s  people %d  [%d/3]"), M.Happiness, HappinessTarget, MarketNames[static_cast<int32>(M.Market)], M.Population, G11),
		FString::Printf(TEXT("Goal 13 CO2 %.0f of %.0f t budget  (now %.0f t/yr)  [%d/3]"), M.CO2UsedTonnes, M.CarbonBudgetTonnes, M.CO2RateTonnesPerYear, G13),
		FString::Printf(TEXT("Power  need %.0f kW = sun+wind %.0f + battery %.0f + coal %.0f + short %.0f  wasted %.0f"), M.DemandKW, M.SunAndWindKW, M.FromBatteriesKW, M.FromCoalKW, M.ShortfallKW, M.WastedKW),
		FString::Printf(TEXT("Money  %d coins  (last month %+d)"), M.Money, M.LastMonthNet)
	};
	// Keys are drawn newest-first, so add bottom line first to keep the order readable.
	for (int32 i = Lines.Num() - 1; i >= 0; --i)
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + i, 0.0f, i == 0 ? FColor::White : FColor(180, 220, 255), Lines[i]);
	}
}

#undef LOCTEXT_NAMESPACE
