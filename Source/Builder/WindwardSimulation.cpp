#include "WindwardSimulation.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GridManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "WindwardPlaceholderArt.h"
#include "WindwardCitizens.h"

#define LOCTEXT_NAMESPACE "Windward"

namespace
{
	const FIntPoint GDirs[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };
	const TCHAR* GCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* GCylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* GPlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* GSolidMaterialPath = TEXT("/Game/CityBuilder/Materials/M_WW_Flat.M_WW_Flat");
	const TCHAR* GFallbackSolidMaterialPath = TEXT("/Game/CityBuilder/Materials/M_BuildingSolid.M_BuildingSolid");
	const TCHAR* GBasicShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const FLinearColor GAsphalt(0.035f, 0.037f, 0.042f, 1.0f);
	const TCHAR* GRoadMaterialPath = TEXT("/Game/CityBuilder/Materials/M_RoadTile.M_RoadTile");
	const TCHAR* GCoalSmokeParticlePath = TEXT("/Game/StarterContent/Particles/P_Smoke.P_Smoke");
}

AWindwardSimulation::AWindwardSimulation()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Citizens = CreateDefaultSubobject<UWindwardCitizensComponent>(TEXT("Citizens"));

	// The north strip comes first, so the other three only get the cells below it.
	auto AddDistrict = [this](const FText& Name, FIntPoint MinCell, FIntPoint MaxCell, float Support, const FLinearColor& Color)
	{
		FWindwardDistrictArea& D = Districts.AddDefaulted_GetRef();
		D.Name = Name;
		D.MinCell = MinCell;
		D.MaxCell = MaxCell;
		D.StartSupport = Support;
		D.Color = Color;
	};
	constexpr int32 Far = 9999;
	AddDistrict(LOCTEXT("NorthRidge", "North Ridge"), FIntPoint(0, 0), FIntPoint(Far, 7), 40.0f, FLinearColor(0.10f, 0.35f, 0.20f));
	AddDistrict(LOCTEXT("HillsideSuburbs", "Hillside Suburbs"), FIntPoint(0, 0), FIntPoint(13, Far), 55.0f, FLinearColor(0.50f, 0.38f, 0.08f));
	AddDistrict(LOCTEXT("HarbourOldTown", "Harbour Old Town"), FIntPoint(14, 0), FIntPoint(20, Far), 50.0f, FLinearColor(0.08f, 0.28f, 0.50f));
	AddDistrict(LOCTEXT("IndustrialQuarter", "Industrial Quarter"), FIntPoint(21, 0), FIntPoint(Far, Far), 45.0f, FLinearColor(0.45f, 0.14f, 0.10f));
	OppositionName = LOCTEXT("OppositionName", "Keep Windward Working");
	GreenTideName = LOCTEXT("GreenTideName", "Green Tide");
	RiversideName = LOCTEXT("Riverside", "Riverside");

	auto AddPromise = [this](const TCHAR* Id, EWindwardPromiseRule Rule, const FText& Title, const FText& Detail, float Target = 0.0f) -> FWindwardPromiseInfo&
	{
		FWindwardPromiseInfo& P = PromiseTable.AddDefaulted_GetRef();
		P.Id = Id;
		P.Rule = Rule;
		P.Title = Title;
		P.Detail = Detail;
		P.Target = Target;
		return P;
	};
	AddPromise(TEXT("NoBlackouts"), EWindwardPromiseRule::NoBlackouts, LOCTEXT("PromBlackouts", "No blackouts"), LOCTEXT("PromBlackoutsD", "Not one blackout, except by the boiler failure"));
	AddPromise(TEXT("CutBills"), EWindwardPromiseRule::LowBills, LOCTEXT("PromBills", "Cut bills"), LOCTEXT("PromBillsD", "Final year: bill max {0}%, blackout months max {1}"), 7.0f).MaxBlackoutMonths = 3;
	FWindwardPromiseInfo& KeepJobs = AddPromise(TEXT("KeepCoalJobs"), EWindwardPromiseRule::KeepCoalJobs, LOCTEXT("PromJobs", "Keep coal jobs until year 4"), LOCTEXT("PromJobsD", "The plant keeps {0} jobs for the first 3 years"), 80.0f);
	KeepJobs.BeforeMonth = 37;
	KeepJobs.NotWith = { TEXT("CloseCoal") };
	AddPromise(TEXT("CleanPower"), EWindwardPromiseRule::CleanPower, LOCTEXT("PromClean", "{0}% clean power"), LOCTEXT("PromCleanD", "Average of the final year"), 50.0f);
	AddPromise(TEXT("CloseCoal"), EWindwardPromiseRule::CloseCoal, LOCTEXT("PromCoal", "Close coal"), LOCTEXT("PromCoalD", "You close the plant before a climate emergency does"));
	AddPromise(TEXT("ProtectNorthRidge"), EWindwardPromiseRule::ProtectDistrict, LOCTEXT("PromRidge", "Protect North Ridge"), LOCTEXT("PromRidgeD", "No wind, solar or battery built there")).District = 0;
	AddPromise(TEXT("FloodProof"), EWindwardPromiseRule::FloodProof, LOCTEXT("PromFlood", "Flood-proof Riverside"), LOCTEXT("PromFloodD", "Defences finished before the flood"));

	auto AddEvent = [this](const TCHAR* Id, int32 Month, EWindwardEventType Type, const FText& Title, const FText& Text) -> FWindwardStoryEvent&
	{
		FWindwardStoryEvent& E = StoryEvents.AddDefaulted_GetRef();
		E.Id = Id;
		E.Month = Month;
		E.Type = Type;
		E.Title = Title;
		E.Text = Text;
		return E;
	};
	auto AddButton = [](FWindwardStoryEvent& E, const FText& Label, int32 Cost = 0, int32 Months = 0)
	{
		FWindwardEventButton& B = E.Buttons.AddDefaulted_GetRef();
		B.Label = Label;
		B.Cost = Cost;
		B.Months = Months;
	};
	FWindwardStoryEvent& Boiler = AddEvent(TEXT("BoilerFailure"), 3, EWindwardEventType::BoilerFailure, LOCTEXT("EvBoiler", "Boiler failure"),
		LOCTEXT("EvBoilerT", "A boiler at the coal plant has burst, and the plant can only make part of the power the town needs. Harbour Old Town goes dark first. A repair crew can have it running again next month. If you wait for spare parts, it takes three months."));
	Boiler.Amount = 60.0f;
	Boiler.District = 2;
	AddButton(Boiler, LOCTEXT("EvBoilerRepair", "Repair, {0} coins"), 300, 1);
	AddButton(Boiler, LOCTEXT("EvBoilerWait", "Wait"), 0, 3);
	AddButton(AddEvent(TEXT("CalmForecast"), 19, EWindwardEventType::Message, LOCTEXT("EvForecast", "Weather forecast"),
		LOCTEXT("EvForecastT", "Forecasters expect a long calm spell: hardly any wind for two months, starting next month. Turbines will make very little power.")),
		LOCTEXT("EvOk", "OK"));
	FWindwardStoryEvent& Calm = AddEvent(TEXT("CalmSpell"), 20, EWindwardEventType::CalmSpell, LOCTEXT("EvCalm", "Calm spell"),
		LOCTEXT("EvCalmT", "The wind has died down, and it will stay calm for two months."));
	Calm.Months = 2;
	Calm.ShownFromMonth = 19;
	FWindwardStoryEvent& FloodForecast = AddEvent(TEXT("FloodForecast"), 24, EWindwardEventType::Message, LOCTEXT("EvFloodForecast", "Flood forecast"),
		LOCTEXT("EvFloodForecastT", "Forecasters expect the river to flood Riverside in a year, in December 2027. Repairs would cost 2,000 coins, and the homes, the school and the clinic there would have no power for a month. Defences take two months and must be finished before then. You can also build them later, in the Events tab of the Town Hall."));
	AddButton(FloodForecast, LOCTEXT("EvFloodBuild", "Build defences, {0} coins"));
	FloodForecast.Buttons[0].bBuildsDefences = true;
	AddButton(FloodForecast, LOCTEXT("EvFloodLater", "Not now"));
	FWindwardStoryEvent& Flood = AddEvent(TEXT("Flood"), 36, EWindwardEventType::Flood, LOCTEXT("EvFlood", "Flood"),
		LOCTEXT("EvFloodT", "The river has burst its banks. Riverside is under water and has no power this month, and the repairs are expensive."));
	Flood.ShownFromMonth = 24;
	Flood.Cost = 2000;
	Flood.Support = -5;
	// Off, and without a month: nobody has decided yet when these two should happen.
	FWindwardStoryEvent& Heat = AddEvent(TEXT("Heatwave"), 0, EWindwardEventType::Heatwave, LOCTEXT("EvHeat", "Heatwave"),
		LOCTEXT("EvHeatT", "It is hot, and everyone runs fans and coolers in the evening. Homes near a park stay cooler and need less."));
	Heat.bEnabled = false;
	Heat.Amount = 0.2f;
	FWindwardStoryEvent& Fuel = AddEvent(TEXT("FuelShock"), 0, EWindwardEventType::FuelShock, LOCTEXT("EvFuel", "Fuel shock"),
		LOCTEXT("EvFuelT", "The price of coal has jumped, and traders expect it to stay high for a year."));
	Fuel.bEnabled = false;
	Fuel.Amount = 0.25f;
	Fuel.Months = 12;
	// No month: a consultation that fails opens it. {0} building, {1} district, {2} Support, the rest from the Planning values.
	FWindwardStoryEvent& Petition = AddEvent(TEXT("Petition"), 0, EWindwardEventType::Petition, LOCTEXT("EvPetition", "Petition"),
		LOCTEXT("EvPetitionT", "People in {1} have signed a petition against the {0}. Support there is {2}. A public meeting listens to them: Support of {3} or more a month later approves the plan. A smaller design makes {4}% less power and {5}% less noise, and is approved now. Pushing it through costs {6} Support there, and brings a {7}% chance of a protest that delays the start by {8} months."));
	Petition.bEnabled = false;
	AddButton(Petition, LOCTEXT("EvPetitionMeet", "Public meeting, {0} coins"));
	Petition.Buttons[0].Action = EWindwardButtonAction::HoldMeeting;
	AddButton(Petition, LOCTEXT("EvPetitionSmall", "Smaller design"));
	Petition.Buttons[1].Action = EWindwardButtonAction::SmallerDesign;
	AddButton(Petition, LOCTEXT("EvPetitionPush", "Push through"));
	Petition.Buttons[2].Action = EWindwardButtonAction::PushThrough;

	auto AddOffer = [&](const TCHAR* Id, int32 Month, const FText& Title, const FText& Text, const TCHAR* Building, float ClaimKW, float RealKW) -> FWindwardStoryEvent&
	{
		FWindwardStoryEvent& E = AddEvent(Id, Month, EWindwardEventType::Offer, Title, Text);
		E.Building = TSoftObjectPtr<UWindwardBuildingData>(FSoftObjectPath(Building));
		E.ClaimKW = ClaimKW;
		E.RealKW = RealKW;
		AddButton(E, LOCTEXT("EvOfferAccept", "Accept"));
		E.Buttons[0].Action = EWindwardButtonAction::AcceptOffer;
		AddButton(E, LOCTEXT("EvOfferCheck", "Check the claim, {0} coins"), 100);
		E.Buttons[1].Action = EWindwardButtonAction::CheckClaim;
		AddButton(E, LOCTEXT("EvOfferDecline", "Decline"));
		E.TestButton = 2;
		return E;
	};
	FWindwardStoryEvent& Wrenhallow = AddOffer(TEXT("WrenhallowOffer"), 9, LOCTEXT("EvWrenhallow", "Wrenhallow Solar"),
		LOCTEXT("EvWrenhallowT", "Wrenhallow Solar offers to build a solar farm beside one of our powered roads. It costs the town nothing, and the company owns it and sells the power. The brochure promises up to {0} kW of clean power."),
		TEXT("/Game/CityBuilder/Buildings/DA_CommunitySolar.DA_CommunitySolar"), 250.0f, 125.0f);
	Wrenhallow.CheckedText = LOCTEXT("EvWrenhallowC", "Your engineer has checked the figures: it will make {1} kW at most, not {0} kW.");
	Wrenhallow.AvoidDistrict = 0;
	FWindwardStoryEvent& Skerrowby = AddOffer(TEXT("SkerrowbyOffer"), 14, LOCTEXT("EvSkerrowby", "Skerrowby Wind"),
		LOCTEXT("EvSkerrowbyT", "Skerrowby Wind offers to build a wind turbine of up to {0} kW in North Ridge. It costs the town nothing, and the company owns it and sells the power. The plan needs a consultation, and people there are already collecting signatures against it. Once it is approved, the company also builds the road and the power line to it."),
		TEXT("/Game/CityBuilder/Buildings/DA_CommunityWind.DA_CommunityWind"), 500.0f, 500.0f);
	Skerrowby.CheckedText = LOCTEXT("EvSkerrowbyC", "Your engineer has checked the figures: the claim is honest, it can make {1} kW.");
	Skerrowby.District = 0;
	Skerrowby.bCertainPetition = true;
	Skerrowby.bBuildsRoad = true;
	Skerrowby.RoadFrom = FIntPoint(20, 10);
	FWindwardStoryEvent& Scandal = AddEvent(TEXT("WrenhallowScandal"), 30, EWindwardEventType::Scandal, LOCTEXT("EvScandal", "Wrenhallow scandal"),
		LOCTEXT("EvScandalT", "Reporters found that the Wrenhallow solar farm makes half of what the company claimed, and that the town never checked. People feel misled."));
	Scandal.Offer = TEXT("WrenhallowOffer");
	Scandal.Support = -10;

	auto AddNote = [this](EWindwardNoteTrigger Trigger, const FText& Title, const FText& Text, float Amount = 0.0f)
	{
		FWindwardFieldNote& N = FieldNotes.AddDefaulted_GetRef();
		N.Trigger = Trigger;
		N.Title = Title;
		N.Text = Text;
		N.Amount = Amount;
	};
	AddNote(EWindwardNoteTrigger::Blackout, LOCTEXT("NoteLights", "Lights out"),
		LOCTEXT("NoteLightsT", "Demand was higher than supply, so the buildings furthest from the power source went dark. Add wind or a battery, or keep coal as backup."));
	AddNote(EWindwardNoteTrigger::SolarSunset, LOCTEXT("NoteSunset", "After sunset"),
		LOCTEXT("NoteSunsetT", "Solar makes nothing at night, just as the lights come on. Wind or a charged battery has to fill the gap."));
	AddNote(EWindwardNoteTrigger::WastedPower, LOCTEXT("NoteSpare", "Spare power"),
		LOCTEXT("NoteSpareT", "You made more clean power than the town could use. A battery stores it for the evening. El Hierro, in the Canary Islands, stores spare wind by pumping water uphill."));
	AddNote(EWindwardNoteTrigger::BatteryFull, LOCTEXT("NoteFull", "Battery full"),
		LOCTEXT("NoteFullT", "One full battery can cover a calm night, but not a long calm spell. That takes more storage or a second source."));
	AddNote(EWindwardNoteTrigger::PriceChange, LOCTEXT("NotePrices", "Power prices"),
		LOCTEXT("NotePricesT", "A higher price earns the town more but raises every bill. A lower price does the opposite. Voters notice both."));
	AddNote(EWindwardNoteTrigger::EnergyPoor, LOCTEXT("NotePoverty", "Energy poverty"),
		LOCTEXT("NotePovertyT", "Homes that spend over 10% of their income on energy are energy poor. Insulation cuts the bill for good."), 20.0f);
	AddNote(EWindwardNoteTrigger::CommunityShares, LOCTEXT("NoteShares", "Shared ownership"),
		LOCTEXT("NoteSharesT", "When residents own part of a turbine, they earn from it and back it. Local ownership helped Sams\u00F8, in Denmark, win support for wind power."));
	AddNote(EWindwardNoteTrigger::CoalAnnounced, LOCTEXT("NoteCoal", "Closing coal fairly"),
		LOCTEXT("NoteCoalT", "Closing the plant ends 80 jobs. Announce early, retrain workers and bring in new work. The UK announced its coal phase-out in 2015 and closed its last plant in 2024."));
	AddNote(EWindwardNoteTrigger::CarbonBudget, LOCTEXT("NoteBudget", "Half the budget"),
		LOCTEXT("NoteBudgetT", "A carbon budget counts the total, so cutting early saves more than cutting late."), 50.0f);
	AddNote(EWindwardNoteTrigger::FloodForecast, LOCTEXT("NoteFlood", "Plan for floods"),
		LOCTEXT("NoteFloodT", "Defences cost 1,000 coins. Flood repairs cost 2,000. Preparing is cheaper than repairing."));
	AddNote(EWindwardNoteTrigger::Consultation, LOCTEXT("NotePlanning", "Planning"),
		LOCTEXT("NotePlanningT", "Big projects change places people care about. Listening early is usually faster than fighting a protest later."));
	AddNote(EWindwardNoteTrigger::InvestorOffer, LOCTEXT("NoteClaim", "Check the claim"),
		LOCTEXT("NoteClaimT", "Greenwashing makes something look greener than it is. Ask for the real figures before you sign."));
	MonthHints = {
		LOCTEXT("Hint1", "Click the coal plant. It makes all your power and all your smoke."),
		LOCTEXT("Hint2", "Point at Power now. Demand jumps when the evening lights come on."),
		LOCTEXT("Hint3", "Repairing the boiler costs 300 coins. Waiting means 3 months of power cuts."),
		LOCTEXT("Hint4", "Press M and open Funding. A green loan can pay for your first turbine."),
		LOCTEXT("Hint5", "The grant needs Awareness of 35. Run information campaigns in the Districts tab."),
		LOCTEXT("Hint6", "The Clean Islands Grant is open. You need 600 coins, Support of 45 and Awareness of 35."),
	};

#if WITH_EDITORONLY_DATA
	// The simulation runs the whole city, so World Partition must never stream it out.
	bIsSpatiallyLoaded = false;
#endif
}

template <typename Fn>
void AWindwardSimulation::ForEachInRing(const FWindwardBuilding& B, int32 Radius, Fn&& Callback) const
{
	for (int32 Y = B.Origin.Y - Radius; Y < B.Origin.Y + B.Size.Y + Radius; ++Y)
	{
		for (int32 X = B.Origin.X - Radius; X < B.Origin.X + B.Size.X + Radius; ++X)
		{
			const FIntPoint C(X, Y);
			const float D = RingDistance(B, C);
			if (D <= Radius && InBounds(C))
			{
				Callback(C, D);
			}
		}
	}
}

/** Visits every cell a smoke source reaches this month, with the pollution it adds there (wind-stretched plume). */
template <typename Fn>
void AWindwardSimulation::ForEachPlumeCell(const FIntPoint& Origin, const FIntPoint& Size, float Pollution, int32 Radius, Fn&& Callback) const
{
	float Down, Up, Strength;
	PlumeMultipliers(Down, Up, Strength);
	const float R = static_cast<float>(Radius);
	const int32 Reach = FMath::CeilToInt(R * FMath::Max(Down, 1.0f));
	const FVector2D Perp(-PlumeDir.Y, PlumeDir.X);
	const int32 X1 = Origin.X + Size.X - 1;
	const int32 Y1 = Origin.Y + Size.Y - 1;
	for (int32 Y = Origin.Y - Reach; Y <= Y1 + Reach; ++Y)
	{
		for (int32 X = Origin.X - Reach; X <= X1 + Reach; ++X)
		{
			const FIntPoint C(X, Y);
			if (!InBounds(C))
			{
				continue;
			}
			// Offset from the nearest point of the footprint.
			const int32 OffX = X < Origin.X ? X - Origin.X : X > X1 ? X - X1 : 0;
			const int32 OffY = Y < Origin.Y ? Y - Origin.Y : Y > Y1 ? Y - Y1 : 0;
			const FVector2D V(static_cast<double>(OffX), static_cast<double>(OffY));
			if (R <= 0.0f)
			{
				if (V.IsNearlyZero())
				{
					Callback(C, Pollution * Strength);
				}
				continue;
			}
			const float Along = FVector2D::DotProduct(V, PlumeDir);
			const float Across = FVector2D::DotProduct(V, Perp);
			const float AlongReach = R * (Along >= 0.0f ? Down : Up);
			const float Dist = R * FMath::Sqrt(FMath::Square(Along / FMath::Max(AlongReach, 0.01f)) + FMath::Square(Across / R));
			if (Dist <= R)
			{
				Callback(C, Pollution * Strength * (1.0f - Dist / (R + 1.0f)));
			}
		}
	}
}

// ============================================================ Setup

void AWindwardSimulation::BeginPlay()
{
	Super::BeginPlay();
	StartNewGame();
	OnGameStarted.Broadcast();
}

namespace
{
	/** Moves a random stream on one step and returns 0-1. */
	float StepRandomStream(uint32& State)
	{
		State = static_cast<uint32>((static_cast<uint64>(State) * 16807ull) % 2147483647ull);
		return static_cast<float>(State - 1) / 2147483646.0f;
	}

	/** Scrambles the game seed, so the weather does not copy the main stream and seeds 1, 2, 3 do not start alike. */
	uint32 MakeWeatherSeed(uint32 GameSeed)
	{
		uint32 H = GameSeed;
		H ^= H >> 16;
		H *= 0x85ebca6bu;
		H ^= H >> 13;
		H *= 0xc2b2ae35u;
		H ^= H >> 16;
		return H % 2147483646u + 1u;
	}
}

/** The one place a game starts from: used by BeginPlay and the reset. Every piece of simulation state is set here. */
void AWindwardSimulation::StartNewGame()
{
	// ----- Remove the previous town (nothing to remove on the first start) -----
	for (const FWindwardBuilding& B : Buildings)
	{
		if (AActor* Visual = B.Visual.Get())
		{
			Visual->Destroy();
		}
	}
	Buildings.Reset();
	for (const TPair<FIntPoint, TWeakObjectPtr<AActor>>& Pair : RoadVisuals)
	{
		if (AActor* Road = Pair.Value.Get())
		{
			Road->Destroy();
		}
	}
	RoadVisuals.Reset();
	for (const TPair<FIntPoint, TWeakObjectPtr<AActor>>& Pair : PowerLineVisuals)
	{
		if (AActor* Line = Pair.Value.Get())
		{
			Line->Destroy();
		}
	}
	PowerLineVisuals.Reset();
	Pops.Reset();
	Puffs.Reset();
	LastSpinWind = -1;
	OverlayRefreshTimer = 0.0f;
	bStartingTownPlaced = false;
	NextBuildingId = 1;

	// ----- Progress, random numbers and clock -----
	Seed = static_cast<uint32>(FMath::Max(1, RandomSeed));
	WeatherSeed = MakeWeatherSeed(Seed);
	MilestoneIndex = 0;
	SaidFlags.Reset();
	bGameOver = false;
	bPaused = false;
	bMenuOpen = false;
	Speed = 1.0f;
	TotalHours = StartHour;
	HourAccumulator = 0.5f;
	ExactHourOfDay = FMath::Fmod(static_cast<float>(StartHour) + 0.5f, 24.0f);

	// ----- Money, month totals and last month's figures -----
	Metrics = FWindwardMetrics();
	Metrics.Money = StartingMoney;
	MonthsPastDebtLimit = 0;
	bClimateEmergency = false;
	BlackoutMonths.Reset();
	CleanMonths.Reset();
	ReportHistory.Reset();
	ScoreHistory.Reset();
	bYearCardOpen = false;
	EmergencyMonth = 0;
	LedgerHistory.Reset();
	CurrentLedger = FWindwardLedger();
	CurrentLedger.Month = 1;
	Tariff = EWindwardTariff::Fair;
	ClearLoan();
	GrantStatus = EWindwardGrantStatus::NotTaken;
	GrantPromise = EWindwardGrantPromise::CleanPower;
	GrantDeadlineMonth = 0;
	DistrictStates.Reset();
	for (const FWindwardDistrictArea& Area : Districts)
	{
		FWindwardDistrict& D = DistrictStates.AddDefaulted_GetRef();
		D.Support = FMath::Clamp(Area.StartSupport, 0.0f, 100.0f);
		D.Awareness = FMath::Clamp(StartAwareness, 0.0f, 100.0f);
	}
	Opposition = 0.0f;
	GreenTide = 0.0f;
	Result = FWindwardGameResult();
	Promises.Reset();
	bChoosingPromises = false;
	bTermStarted = false;
	PromiseBlackoutMonths = 0;
	bMonthPromiseBlackout = false;
	BillMonths.Reset();
	DistrictsWithNewPower.Reset();
	EventQueue.Reset();
	AcceptedOffers.Reset();
	CheckedOffers.Reset();
	ActiveEvents.Reset();
	EventChoices.Reset();
	bPickLastButton = false;
	Notes.Reset();
	NotesClosed = 0;
	bAnswerEvents = false;
	DefencesReadyAtHour = -1;
	bFlooded = false;
	for (const FWindwardStoryEvent& E : StoryEvents)
	{
		if (E.bEnabled && E.Month < 2)
		{
			UE_LOG(LogTemp, Warning, TEXT("Windward event %s is on, but needs a month of 2 or later to start."), *E.Id.ToString());
		}
	}
	bRetrainingOpen = false;
	Retrained = 0;
	MonthDemandKWh = 0.0f;
	MonthUsedKWh = 0.0f;
	MonthCleanKWh = 0.0f;
	MonthCoalKWh = 0.0f;
	MonthSoldKWh = 0.0f;
	MonthSales = 0.0f;
	MonthCoalCO2 = 0.0f;
	MonthBlackoutHours = 0;
	CO2Committed = 0.0f;
	LastMonthCleanPercent = 0.0f;
	CoalReferenceCO2PerMWh = 1.0f;

	// ----- Wind: the first month's smoke drifts with the prevailing wind at medium strength -----
	TodayWind = EWindwardWind::Medium;
	TodayWindTowardDegrees = PrevailingWindTowardDegrees;
	MonthWindSum = FVector2D::ZeroVector;
	MonthWindFactorSum = 0.0f;
	MonthWindDays = 0;
	PlumeDir = FVector2D(FMath::Cos(FMath::DegreesToRadians(PrevailingWindTowardDegrees)), FMath::Sin(FMath::DegreesToRadians(PrevailingWindTowardDegrees)));
	PlumePush = 1.0f;

	// ----- Grid and starting town -----
	NetworkStreetlights.Reset();
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	bRoadGridDirty = true;
	InitGrid();
	if (bRoadDrivenGrid && GridManager)
	{
		// Roads make the grid: the world-wide grid lines are hidden, only road-side cells are drawn.
		GridManager->bDrawDebugGrid = false;
	}
	BuildStartingTown();
	bStartingTownPlaced = true;
	RebuildNetworks();
	for (FWindwardBuilding& B : Buildings)
	{
		// The starting town was already running, so losing power in the very first hour is a blackout too.
		B.bEverPowered = B.bConnectedToPower;
	}
	RecalculateEnvironment();

	// Market starts in the state that matches the starting town's happiness.
	Metrics.Market = Metrics.Happiness < MarketPartlyOpenAt ? EWindwardMarketState::Empty
		: Metrics.Happiness < MarketBusyAt ? EWindwardMarketState::PartlyOpen : EWindwardMarketState::Busy;
	RecalculateEnvironment();

	// Carbon budget: the starting town's yearly CO2 if coal covers all demand.
	const float StartDemandKW = TownDemandKW();
	bool bHasCoal = false;
	for (const FWindwardBuilding& B : Buildings)
	{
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

	// What the goal scores compare with.
	StartWorkers = Metrics.Workers;
	StartAverageSupport = GetAverageSupport();
	StartDistrictPeople.Reset();
	for (const FWindwardDistrict& D : DistrictStates)
	{
		StartDistrictPeople.Add(D.People);
	}
	StartHouseholdDayKW = StartHouseholdEveningKW = 0.0f;
	int32 StartHouseholds = 0;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.Data->Role == EWindwardRole::Home && B.bLivedIn && B.IsBuilt())
		{
			StartHouseholds += GetHouseholds(B);
			StartHouseholdDayKW += UseAt(B, false);
			StartHouseholdEveningKW += UseAt(B, true);
		}
	}
	StartHouseholdDayKW /= FMath::Max(1, StartHouseholds);
	StartHouseholdEveningKW /= FMath::Max(1, StartHouseholds);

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
	bBounded = !bUnboundedWorld;

	CellBuilding.Reset(INDEX_NONE);
	RoadLayer.Reset(0);
	LineLayer.Reset(0);
	ZoneLayer.Reset(0);
	NetworkOf.Reset(INDEX_NONE);
	PollutionLayer.Reset(0.0f);
	NoiseLayer.Reset(0);
	ParkRing.Reset(0);
	MarketRing.Reset(0);
	IdToIndex.Reset();

	if (!GridManager)
	{
		UE_LOG(LogTemp, Warning, TEXT("WindwardSimulation: no GridManager in the level. Using a %dx%d grid with no visuals."), Width, Height);
	}
	else
	{
		// Free every cell first, or the old town's cells would block the new one.
		GridManager->ResetGrid();
		RebuildNonRoadGroundTiles();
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
		AddRoadCells(Cells, false, Seg.bWithPowerLine);
	}
	RebuildNonRoadGroundTiles();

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

	if (!IsPaused() && !bGameOver && SecondsPerGameHour > 0.0f)
	{
		HourAccumulator += DeltaTime * Speed / SecondsPerGameHour;
		int32 Steps = 0;
		while (HourAccumulator >= 1.0f && Steps < 500 && !bGameOver && !IsPaused())
		{
			HourAccumulator -= 1.0f;
			StepHour();
			++Steps;
		}
	}
	ExactHourOfDay = FMath::Fmod(static_cast<float>(TotalHours % 24) + FMath::Clamp(HourAccumulator, 0.0f, 1.0f), 24.0f);
	UpdateDayNightAndFog(DeltaTime);

	if (bEnvironmentDirty)
	{
		RecalculateEnvironment();
		RefreshMetrics();
	}

	if (bRoadGridDirty)
	{
		RebuildRoadGrid();
	}
	if (bPowerMarksDirty)
	{
		RebuildPowerMarks();
	}
	UpdateSmoke(DeltaTime);
	if (Overlay != EWindwardOverlay::None)
	{
		OverlayRefreshTimer -= DeltaTime;
		if (OverlayRefreshTimer <= 0.0f)
		{
			OverlayRefreshTimer = 0.5f;
			RefreshOverlay();
		}
	}
	UpdatePops(DeltaTime);
	UpdateTurbineSpin();

	if (bDrawDebugLayers)
	{
		DrawDebugLayers();
	}
	if (bShowDebugOnScreen)
	{
		ShowDebugText();
	}
}

int32 AWindwardSimulation::AdvanceHours(int32 Hours)
{
	const TGuardValue<bool> Answer(bAnswerEvents, FApp::IsUnattended());
	const TGuardValue<bool> Test(bTestCommandRuns, true);
	if (bAnswerEvents)
	{
		AnswerEvents();
	}
	int32 Done = 0;
	while (Done < Hours && !bGameOver && !IsCardOpen())
	{
		StepHour();
		++Done;
	}
	ExactHourOfDay = FMath::Fmod(static_cast<float>(TotalHours % 24) + FMath::Clamp(HourAccumulator, 0.0f, 1.0f), 24.0f);
	return Done;
}

bool AWindwardSimulation::AdvanceToMonthEnd()
{
	const TGuardValue<bool> Answer(bAnswerEvents, true);
	const TGuardValue<bool> Test(bTestCommandRuns, true);
	AnswerEvents();
	const int64 MonthIndex = TotalHours / HoursPerMonth();
	while (!bGameOver && TotalHours / HoursPerMonth() == MonthIndex)
	{
		StepHour();
	}
	ExactHourOfDay = FMath::Fmod(static_cast<float>(TotalHours % 24) + FMath::Clamp(HourAccumulator, 0.0f, 1.0f), 24.0f);
	return TotalHours / HoursPerMonth() != MonthIndex;
}

// ============================================================ Building

int32 AWindwardSimulation::GetBuildCost(const UWindwardBuildingData* Data, EWindwardOwner ForOwner) const
{
	if (!Data)
	{
		return 0;
	}
	switch (ForOwner)
	{
	case EWindwardOwner::Town:      return Data->Cost;
	case EWindwardOwner::Community: return FMath::RoundToInt(Data->Cost * SharesTownPart);
	default:                        return 0;
	}
}

bool AWindwardSimulation::CanChooseOwner(const UWindwardBuildingData* Data) const
{
	return Data && OwnerChoiceBuildings.Contains(Data->GetFName());
}

bool AWindwardSimulation::CanPayAs(const UWindwardBuildingData* Data, EWindwardOwner ForOwner, FText& OutReason) const
{
	if (ForOwner != EWindwardOwner::Town && !CanChooseOwner(Data))
	{
		OutReason = LOCTEXT("PayTownOnly", "Only the town can build this.");
		return false;
	}
	if (ForOwner == EWindwardOwner::Community
		&& !DistrictStates.ContainsByPredicate([this](const FWindwardDistrict& D) { return D.Support > SharesMinSupport; }))
	{
		OutReason = FText::Format(LOCTEXT("PayNoSupport", "No district has Support above {0}."), FMath::FloorToInt(SharesMinSupport));
		return false;
	}
	const int32 TownCost = GetBuildCost(Data, ForOwner);
	if (TownCost > 0 && Metrics.Money < TownCost)
	{
		OutReason = LOCTEXT("NoMoney", "Not enough money.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

int32 AWindwardSimulation::GetRaisingMonthsLeft(const FWindwardBuilding& Building) const
{
	return HoursToMonths(Building.RaisingHoursLeft);
}

bool AWindwardSimulation::IsKeptForRoad(const FIntPoint& C) const
{
	return Buildings.ContainsByPredicate([&C](const FWindwardBuilding& B) { return B.CompanyRoad.Contains(C); });
}

bool AWindwardSimulation::IsSiteFree(const FIntPoint& Origin, const FIntPoint& Size, FText& OutReason) const
{
	for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
	{
		for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
		{
			if (!InBounds(FIntPoint(X, Y)))
			{
				OutReason = LOCTEXT("OffMap", "Off the map.");
				return false;
			}
			const EWindwardTerrain Ground = GetTerrainAt(FIntPoint(X, Y));
			if (Ground != EWindwardTerrain::Land)
			{
				OutReason = Ground == EWindwardTerrain::Water ? LOCTEXT("Water", "Needs land, not water.") : LOCTEXT("Hill", "Too steep to build on.");
				return false;
			}
		}
	}
	for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
	{
		for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
		{
			const FIntPoint C(X, Y);
			const FIntPoint I = C;
			const bool bGridBlocked = GridBlocked(C);
			if (CellBuilding.Get(I) != INDEX_NONE || RoadLayer.Get(I) || LineLayer.Get(I) || bGridBlocked || IsKeptForRoad(C))
			{
				OutReason = LOCTEXT("Taken", "Space is taken.");
				return false;
			}
		}
	}
	return true;
}

bool AWindwardSimulation::CanPlaceBuilding(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, FText& OutReason, bool bIgnoreCost, EWindwardOwner ForOwner) const
{
	if (!Data)
	{
		OutReason = LOCTEXT("NoData", "Pick a building first.");
		return false;
	}

	const FIntPoint Size = bRotated ? FIntPoint(Data->Footprint.Y, Data->Footprint.X) : Data->Footprint;
	if (!IsSiteFree(Origin, Size, OutReason))
	{
		return false;
	}
	if (Data->bNeedsRoadAccess && !TouchesRoad(Origin, Size))
	{
		OutReason = LOCTEXT("NoRoad", "Front edge must touch a road.");
		return false;
	}
	if (!bIgnoreCost)
	{
		if (!CanPayAs(Data, ForOwner, OutReason))
		{
			return false;
		}
		if (ForOwner == EWindwardOwner::Community)
		{
			// Same cell as AddSupport uses, for a building on the border of two districts.
			const int32 District = GetDistrictAt(Origin);
			if (!DistrictStates.IsValidIndex(District))
			{
				OutReason = LOCTEXT("PayNoDistrict", "Community shares need a district.");
				return false;
			}
			if (DistrictStates[District].Support <= SharesMinSupport)
			{
				OutReason = FText::Format(LOCTEXT("PaySupport", "{0} needs Support above {1} (now {2})."),
					Districts[District].Name, FMath::FloorToInt(SharesMinSupport), FMath::FloorToInt(DistrictStates[District].Support));
				return false;
			}
		}
	}

	OutReason = FText::GetEmpty();
	return true;
}

int32 AWindwardSimulation::PlaceBuilding(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, bool bPlayerBuilt, bool bLivedIn, EWindwardOwner ForOwner)
{
	FText Reason;
	if (!CanPlaceBuilding(Data, Origin, bRotated, Reason, !bPlayerBuilt, ForOwner))
	{
		return INDEX_NONE;
	}
	return PlaceUnchecked(Data, Origin, bRotated, bPlayerBuilt, bLivedIn, ForOwner);
}

int32 AWindwardSimulation::PlaceUnchecked(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, bool bPlayerBuilt, bool bLivedIn, EWindwardOwner ForOwner,
	const FWindwardStoryEvent* Offer, const TArray<FIntPoint>& Road)
{
	FWindwardBuilding B;
	B.Id = NextBuildingId++;
	B.Data = Data;
	B.Origin = Origin;
	B.Size = bRotated ? FIntPoint(Data->Footprint.Y, Data->Footprint.X) : Data->Footprint;
	B.FacingYaw = ChooseFacingYaw(Origin, B.Size, bRotated);
	if (bStartingTownPlaced && Data->BuildMonths > 0)
	{
		B.BuildHours = static_cast<float>(Data->BuildMonths * HoursPerMonth());
		B.BuildProgress = 0.0f;
	}
	B.bLivedIn = Data->Role != EWindwardRole::Home || bLivedIn;
	B.bPlayerBuilt = bPlayerBuilt;
	B.Owner = ForOwner;
	B.MaxOutputKW = Data->MaxOutputKW;
	B.NoisePenalty = Data->NoisePenalty;
	if (ForOwner == EWindwardOwner::Community)
	{
		B.SharesRaised = Data->Cost - GetBuildCost(Data, ForOwner);
		B.RaisingHoursLeft = SharesRaiseMonths * HoursPerMonth();
		B.BuildProgress = 0.0f;
	}
	if (Offer)
	{
		B.MaxOutputKW = Offer->RealKW;
		B.bCertainPetition = Offer->bCertainPetition;
		B.CompanyRoad = Road;
	}
	if (B.bCertainPetition || (bPlayerBuilt && bConsultations && ConsultedBuildings.Contains(Data->GetFName())))
	{
		B.bConsulted = B.bInConsultation = true;
		B.ConsultationHoursLeft = FMath::Max(1, ConsultationMonths) * HoursPerMonth();
		B.BuildProgress = 0.0f;
	}

	if (bPlayerBuilt)
	{
		B.PaidCost = GetBuildCost(Data, ForOwner);
		AddLedger(TEXT("Building"), LOCTEXT("LedgerBuilding", "New buildings"), -B.PaidCost, true);
		// After a consultation it counts when building starts.
		CO2Committed += B.bConsulted ? 0.0f : Data->EmbodiedCO2Tonnes;
	}

	for (int32 Y = Origin.Y; Y < Origin.Y + B.Size.Y; ++Y)
	{
		for (int32 X = Origin.X; X < Origin.X + B.Size.X; ++X)
		{
			const FIntPoint C(X, Y);
			CellBuilding.Set(C, B.Id);
			ZoneLayer.Set(C, 0);
			SetGridOccupied(C, true);
		}
	}

	SpawnVisual(B);
	const int32 Index = Buildings.Add(B);
	IdToIndex.Add(B.Id, Index);
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	bRoadGridDirty = true;

	if (!B.IsWaitingToStart())
	{
		StartBuilding(B);
	}
	if (B.bInConsultation)
	{
		UE_LOG(LogTemp, Display, TEXT("Windward planning, month %d | %s at (%d,%d), %s: in consultation"), CurrentLedger.Month, *Data->GetName(), Origin.X, Origin.Y,
			*StaticEnum<EWindwardOwner>()->GetNameStringByValue(static_cast<int64>(ForOwner)));
		GiveNotes(EWindwardNoteTrigger::Consultation);
	}
	else if (bPlayerBuilt)
	{
		WelcomeOwner(Buildings[Index]);
	}

	if (bPlayerBuilt && Data->Role == EWindwardRole::Wind)
	{
		Say(TEXT("Fisher"), TEXT("The wind has run this island for generations. Good to see it pay the bills too."), TEXT("FirstWind"));

		bool bNearHome = false;
		ForEachInRing(B, Data->NoiseRadius, [&](const FIntPoint& I, float)
		{
			const FWindwardBuilding* Other = FindBuilding(CellBuilding.Get(I));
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

bool AWindwardSimulation::CanRemoveBuilding(int32 BuildingId, FText& OutReason) const
{
	const FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B)
	{
		OutReason = LOCTEXT("RemoveNothing", "Nothing to demolish here.");
		return false;
	}
	if (!B->Data->bPlayerCanRemove)
	{
		OutReason = LOCTEXT("RemoveService", "Town buildings and the coal plant can't be bulldozed. Close coal from its actions instead.");
		return false;
	}
	if (B->Owner != EWindwardOwner::Town)
	{
		OutReason = LOCTEXT("RemoveNotOurs", "The town does not own this, so it can't demolish it.");
		return false;
	}
	if (B->bConsulted && B->IsWaitingToStart())
	{
		OutReason = LOCTEXT("RemoveWaiting", "Not started yet. Withdraw it in the Inspect panel for a full refund.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::RemoveBuilding(int32 BuildingId)
{
	FText Reason;
	if (!CanRemoveBuilding(BuildingId, Reason))
	{
		return false;
	}
	const int32 Index = IdToIndex.FindChecked(BuildingId);

	const FWindwardBuilding& B = Buildings[Index];
	if (B.bPlayerBuilt)
	{
		AddLedger(TEXT("Refund"), LOCTEXT("LedgerRefund", "Demolition refunds"), B.Data->Cost / 2, true);
	}
	TakeDownBuilding(Index);
	return true;
}

void AWindwardSimulation::TakeDownBuilding(int32 Index)
{
	const FWindwardBuilding& B = Buildings[Index];
	for (int32 Y = B.Origin.Y; Y < B.Origin.Y + B.Size.Y; ++Y)
	{
		for (int32 X = B.Origin.X; X < B.Origin.X + B.Size.X; ++X)
		{
			CellBuilding.Set(FIntPoint(X, Y), INDEX_NONE);
			SetGridOccupied(FIntPoint(X, Y), false);
		}
	}
	const FIntPoint RemovedOrigin = B.Origin;
	const FIntPoint RemovedSize = B.Size;
	if (AActor* Visual = B.Visual.Get())
	{
		Visual->Destroy();
	}
	Buildings.RemoveAt(Index);
	RebuildIdIndex();
	for (int32 Y = RemovedOrigin.Y - 1; Y <= RemovedOrigin.Y + RemovedSize.Y; ++Y)
	{
		for (int32 X = RemovedOrigin.X - 1; X <= RemovedOrigin.X + RemovedSize.X; ++X)
		{
			const FIntPoint Adj(X, Y);
			if (HasPowerLine(Adj))
			{
				SpawnPowerLineVisual(Adj);
			}
		}
	}
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	bRoadGridDirty = true;
	RebuildNonRoadGroundTiles();
	RefreshMetrics();
}

// ============================================================ Planning

bool AWindwardSimulation::CanWithdrawProject(int32 BuildingId, FText& OutReason) const
{
	const FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || !B->bConsulted)
	{
		OutReason = LOCTEXT("WithdrawNone", "Only a project that needs a consultation can be withdrawn.");
		return false;
	}
	if (bGameOver)
	{
		OutReason = LOCTEXT("WithdrawGameOver", "The game is over.");
		return false;
	}
	if (!B->IsWaitingToStart())
	{
		OutReason = LOCTEXT("WithdrawLate", "Too late: building has started.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::WithdrawProject(int32 BuildingId)
{
	FText Reason;
	if (!CanWithdrawProject(BuildingId, Reason))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward planning, month %d | not withdrawn: %s"), CurrentLedger.Month, *Reason.ToString());
		return false;
	}
	const int32 Index = IdToIndex.FindChecked(BuildingId);
	const FWindwardBuilding& B = Buildings[Index];
	AddLedger(TEXT("Withdrawn"), LOCTEXT("LedgerWithdrawn", "Withdrawn projects"), B.PaidCost, true);
	if (B.OwnerSupport != 0)
	{
		AddSupport(B.Origin, -B.OwnerSupport, LOCTEXT("SupportWithdrawn", "Project withdrawn"));
	}
	UE_LOG(LogTemp, Display, TEXT("Windward planning, month %d | %s withdrawn, %d coins back"), CurrentLedger.Month, *B.Data->GetName(), B.PaidCost);
	EventQueue.RemoveAll([BuildingId](const FWindwardCard& Card) { return Card.BuildingId == BuildingId; });
	TakeDownBuilding(Index);
	return true;
}

void AWindwardSimulation::WelcomeOwner(FWindwardBuilding& B)
{
	const int32 District = GetDistrictAt(B.Origin);
	const float Before = DistrictStates.IsValidIndex(District) ? DistrictStates[District].Support : 0.0f;
	if (B.Owner == EWindwardOwner::Community)
	{
		AddSupport(B.Origin, SharesSupport, LOCTEXT("SupportShares", "Community shares"));
		GiveNotes(EWindwardNoteTrigger::CommunityShares);
	}
	else if (B.Owner == EWindwardOwner::Developer)
	{
		AddSupport(B.Origin, DeveloperSupport, LOCTEXT("SupportDeveloper", "Private developer"));
	}
	// What it really changed, so withdrawing near 100 takes back no more than that.
	B.OwnerSupport = DistrictStates.IsValidIndex(District) ? FMath::RoundToInt(DistrictStates[District].Support - Before) : 0;
}

void AWindwardSimulation::StartBuilding(const FWindwardBuilding& B)
{
	// The construction jobs start with the building.
	bEnvironmentDirty = true;
	if (B.bConsulted)
	{
		CO2Committed += B.Data->EmbodiedCO2Tonnes;
		UE_LOG(LogTemp, Display, TEXT("Windward planning, month %d | %s: building starts"), CurrentLedger.Month, *B.Data->GetName());
	}
	if (bStartingTownPlaced && (B.Data->Role == EWindwardRole::Wind || B.Data->Role == EWindwardRole::Solar || B.Data->Role == EWindwardRole::Battery))
	{
		DistrictsWithNewPower.Add(GetDistrictAt(B.Origin));
		UpdatePromises(false);
	}
}

void AWindwardSimulation::ApproveProject(FWindwardBuilding& B, bool bProtest)
{
	B.bInConsultation = false;
	B.ConsultationHoursLeft = 0;
	if (B.CompanyRoad.Num() > 0)
	{
		const TArray<FIntPoint> Road = MoveTemp(B.CompanyRoad);
		B.CompanyRoad.Reset();
		const int32 Built = AddRoadCells(Road, false, true);
		UE_LOG(LogTemp, Display, TEXT("Windward planning, month %d | the company builds %d road cells with a power line"), CurrentLedger.Month, Built);
	}
	B.ProtestHoursLeft = bProtest ? ProtestMonths * HoursPerMonth() : 0;
	const int32 District = GetDistrictAt(B.Origin);
	const FString Name = B.Data->DisplayName.ToString();
	Say(TEXT("Planning"), *(DistrictStates.IsValidIndex(District) ? FString::Printf(TEXT("%s in %s: approved."), *Name, *Districts[District].Name.ToString()) : Name + TEXT(": approved.")), NAME_None);
	if (B.ProtestHoursLeft > 0)
	{
		Say(TEXT("Protest"), *FString::Printf(TEXT("People block the site. The start is delayed by %d month%s."), ProtestMonths, ProtestMonths == 1 ? TEXT("") : TEXT("s")), NAME_None);
	}
	WelcomeOwner(B);
	if (!B.IsWaitingToStart())
	{
		StartBuilding(B);
	}
	RefreshMetrics();
}

void AWindwardSimulation::StepConsultations()
{
	if (bGameOver)
	{
		return;
	}
	for (FWindwardBuilding& B : Buildings)
	{
		if (!B.bInConsultation || B.ConsultationHoursLeft <= 0 || --B.ConsultationHoursLeft > 0)
		{
			continue;
		}
		const int32 District = GetDistrictAt(B.Origin);
		const float Support = DistrictStates.IsValidIndex(District) ? DistrictStates[District].Support : 100.0f;
		const int32 Row = StoryEvents.IndexOfByPredicate([](const FWindwardStoryEvent& E) { return E.Type == EWindwardEventType::Petition && E.Buttons.Num() > 0; });
		const bool bApproved = (Support >= ConsultationMinSupport && !B.bCertainPetition) || Row == INDEX_NONE;
		B.bCertainPetition = false;
		UE_LOG(LogTemp, Display, TEXT("Windward planning, month %d | %s: Support %.2f, %s"), CurrentLedger.Month, *B.Data->GetName(), Support, bApproved ? TEXT("approved") : TEXT("petition"));
		if (bApproved)
		{
			ApproveProject(B, false);
		}
		else
		{
			FWindwardCard& Card = EventQueue.AddDefaulted_GetRef();
			Card.Event = Row;
			Card.BuildingId = B.Id;
		}
	}
	if (bAnswerEvents)
	{
		AnswerEvents();
	}
}

int32 AWindwardSimulation::AddRoadCells(const TArray<FIntPoint>& Cells, bool bChargeCost, bool bWithPowerLine)
{
	int32 Built = 0;
	for (const FIntPoint& C : Cells)
	{
		if (!IsBuildable(C) || CellBuilding.Get(C) != INDEX_NONE)
		{
			continue;
		}
		const FIntPoint I = C;
		if (!RoadLayer.Get(I))
		{
			if (bChargeCost && !TrySpend(RoadCostPerCell, TEXT("Roads"), LOCTEXT("LedgerRoads", "Roads")))
			{
				break;
			}
			RoadLayer.Set(I, 1);
			ZoneLayer.Set(I, 0);
			++Built;
			SetGridOccupied(C, true);
			SpawnRoadVisual(C);
			OrientRoadVisual(C);
			for (const FIntPoint& D : GDirs)
			{
				OrientRoadVisual(C + D);
			}
		}
		if (bWithPowerLine)
		{
			LineLayer.Set(I, 1);
			RefreshPowerLineAndNeighbors(C);
		}
	}
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	bRoadGridDirty = true;
	if (Built > 0)
	{
		RebuildNonRoadGroundTiles();
	}
	RefreshMetrics();
	return Built;
}

int32 AWindwardSimulation::AddPowerLineCells(const TArray<FIntPoint>& Cells, bool bChargeCost)
{
	int32 Built = 0;
	for (const FIntPoint& C : Cells)
	{
		if (!InBounds(C) || !HasRoad(C) || CellBuilding.Get(C) != INDEX_NONE || LineLayer.Get(C))
		{
			continue;
		}
		if (bChargeCost && !TrySpend(PowerLineCostPerCell, TEXT("PowerLines"), LOCTEXT("LedgerPowerLines", "Power lines")))
		{
			break;
		}
		LineLayer.Set(C, 1);
		ZoneLayer.Set(C, 0);
		++Built;
		SetGridOccupied(C, true);
		RefreshPowerLineAndNeighbors(C);
	}
	bNetworkDirty = true;
	bRoadGridDirty = true;
	RefreshMetrics();
	return Built;
}

void AWindwardSimulation::ClearCell(FIntPoint Cell)
{
	if (!InBounds(Cell))
	{
		return;
	}
	const FIntPoint I = Cell;
	if (RoadLayer.Get(I))
	{
		RemoveRoadCell(Cell);
		return;
	}
	else if (LineLayer.Get(I))
	{
		LineLayer.Set(I, 0);
		DestroyPowerLineVisual(Cell);
		RefreshPowerLineAndNeighbors(Cell);
	}
	else
	{
		ZoneLayer.Set(I, 0);
	}
	if (GridManager && CellBuilding.Get(I) == INDEX_NONE)
	{
		SetGridOccupied(Cell, RoadLayer.Get(I) || LineLayer.Get(I));
	}
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	bRoadGridDirty = true;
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
		const FIntPoint I = C;
		const bool bGridBlocked = GridBlocked(C);
		if (CellBuilding.Get(I) != INDEX_NONE || RoadLayer.Get(I) || LineLayer.Get(I) || bGridBlocked)
		{
			continue;
		}
		if (Zone != EWindwardZone::None && (!IsNearRoad(C) || !IsBuildable(C)))
		{
			continue;
		}
		ZoneLayer.Set(I, static_cast<uint8>(Zone));
		++Painted;
	}
	bRoadGridDirty = true;
	return Painted;
}

// ============================================================ Actions

bool AWindwardSimulation::RepairHome(int32 BuildingId)
{
	FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || B->Data->Role != EWindwardRole::Home || B->bLivedIn || !TrySpend(RepairCost, TEXT("Repairs"), LOCTEXT("LedgerRepairs", "Home repairs")))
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
	if (!B || B->Data->Role != EWindwardRole::Home || !B->bLivedIn || B->bInsulated || !TrySpend(InsulateCost, TEXT("Insulation"), LOCTEXT("LedgerInsulation", "Insulation")))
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
	if (!B || B->Data->Role != EWindwardRole::Home || !B->bLivedIn || B->bRooftopSolar || !TrySpend(RooftopSolarCost, TEXT("RooftopSolar"), LOCTEXT("LedgerRooftopSolar", "Rooftop solar")))
	{
		return false;
	}
	B->bRooftopSolar = true;
	bNetworkDirty = true;
	UpdateVisual(*B);
	Say(TEXT("Electrician"), TEXT("Panels are up. On a sunny day that roof runs the house and then some."), TEXT("FirstRooftop"));
	return true;
}

bool AWindwardSimulation::CanSetCoalStage(int32 BuildingId, EWindwardCoalStage NewStage, FText& OutReason) const
{
	const FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || B->Data->Role != EWindwardRole::CoalPlant)
	{
		OutReason = LOCTEXT("CoalNone", "This is not a coal plant.");
		return false;
	}
	if (bGameOver)
	{
		OutReason = LOCTEXT("CoalGameOver", "The game is over.");
		return false;
	}
	if (B->CoalStage >= NewStage)
	{
		OutReason = LOCTEXT("CoalNoWayBack", "The plant can't go back a stage.");
		return false;
	}
	if (NewStage == EWindwardCoalStage::Repurposed)
	{
		if (B->CoalStage != EWindwardCoalStage::Closed)
		{
			OutReason = LOCTEXT("CoalCloseFirst", "Close the plant first.");
			return false;
		}
	}
	else if (NewStage != EWindwardCoalStage::Announced && B->CoalStage == EWindwardCoalStage::Open)
	{
		OutReason = LOCTEXT("CoalAnnounceFirst", "Announce the closure first.");
		return false;
	}
	if (NewStage == EWindwardCoalStage::BackupOnly)
	{
		const int32 MonthsLeft = B->CoalAnnouncedMonth + CoalBackupMonths - CurrentLedger.Month;
		if (MonthsLeft > 0)
		{
			OutReason = FText::Format(LOCTEXT("CoalBackupWait", "{0} months after announcing ({1} to go)."), CoalBackupMonths, MonthsLeft);
			return false;
		}
	}
	if (NewStage == EWindwardCoalStage::Closed)
	{
		const int32 MissingKWh = FMath::RoundToInt(GetNightShortfallKWh(BuildingId));
		if (MissingKWh > 0)
		{
			OutReason = FText::Format(LOCTEXT("CoalNightShort", "A calm night is {0} kWh short."), MissingKWh);
			return false;
		}
	}
	const int32 Cost = NewStage == EWindwardCoalStage::Closed ? CoalCloseCost : NewStage == EWindwardCoalStage::Repurposed ? RepurposeCost : 0;
	if (Cost > 0 && Metrics.Money < Cost)
	{
		OutReason = LOCTEXT("CoalNoMoney", "Not enough money.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::SetCoalStage(int32 BuildingId, EWindwardCoalStage NewStage)
{
	if (bNetworkDirty)
	{
		// The night check needs to know what is connected now.
		RebuildNetworks();
	}
	const FString StageName = StaticEnum<EWindwardCoalStage>()->GetNameStringByValue(static_cast<int64>(NewStage));
	FText Reason;
	if (!CanSetCoalStage(BuildingId, NewStage, Reason))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward coal, month %d | not %s: %s"), CurrentLedger.Month, *StageName, *Reason.ToString());
		return false;
	}
	FWindwardBuilding* B = FindBuilding(BuildingId);
	switch (NewStage)
	{
	case EWindwardCoalStage::Announced:
		B->CoalStage = NewStage;
		B->CoalAnnouncedMonth = CurrentLedger.Month;
		AddSupport(B->Origin, CoalAnnounceSupport, LOCTEXT("SupportCoalAnnounced", "Coal closure announced"));
		GiveNotes(EWindwardNoteTrigger::CoalAnnounced);
		break;
	case EWindwardCoalStage::BackupOnly:
		B->CoalStage = NewStage;
		break;
	case EWindwardCoalStage::Closed:
	{
		TrySpend(CoalCloseCost, TEXT("CoalClosure"), LOCTEXT("LedgerCoalClosure", "Closing the coal plant"));
		MarkCoalClosed(*B, false);
		if (CurrentLedger.Month - B->CoalAnnouncedMonth < CoalNoticeMonths)
		{
			AddTownSupport(CoalEarlyCloseSupport, LOCTEXT("SupportCoalEarly", "Coal plant closed at short notice"));
			Say(TEXT("Protesters"), *FString::Printf(TEXT("We were promised time to prepare! Closing the plant with less than %d months' notice is no way to treat a town."), CoalNoticeMonths), NAME_None);
		}
		const int32 Untrained = FMath::Min(B->Data->Jobs, Metrics.Workers) - Retrained;
		if (Untrained > 0)
		{
			Say(TEXT("Technician"), *FString::Printf(TEXT("The plant shut today and %d of us still need retraining before we can take other work."), Untrained), NAME_None);
		}
		break;
	}
	case EWindwardCoalStage::Repurposed:
		TrySpend(RepurposeCost, TEXT("Repurposing"), LOCTEXT("LedgerRepurposing", "Repurposing the coal site"));
		// From here it is a building site like any other, until UpdateConstruction finishes it.
		B->CoalStage = NewStage;
		B->BuildHours = static_cast<float>(RepurposeMonths * HoursPerMonth());
		B->BuildProgress = RepurposeMonths > 0 ? 0.0f : 1.0f;
		CO2Committed += RepurposeCO2Tonnes;
		break;
	default:
		break;
	}
	UE_LOG(LogTemp, Display, TEXT("Windward coal, month %d | %s"), CurrentLedger.Month, *StageName);
	UpdateVisual(*B);
	bNetworkDirty = true;
	bEnvironmentDirty = true;
	return true;
}

void AWindwardSimulation::MarkCoalClosed(FWindwardBuilding& B, bool bForced)
{
	B.CoalStage = EWindwardCoalStage::Closed;
	B.bForcedClosed = bForced;
	UpdateVisual(B);
	bNetworkDirty = true;
	bEnvironmentDirty = true;
}

bool AWindwardSimulation::ForceCloseCoal()
{
	bool bAny = false;
	for (FWindwardBuilding& B : Buildings)
	{
		if (B.Data->Role == EWindwardRole::CoalPlant && B.IsCoalRunning())
		{
			MarkCoalClosed(B, true);
			bAny = true;
			UE_LOG(LogTemp, Display, TEXT("Windward coal, month %d | Closed by force"), CurrentLedger.Month);
		}
	}
	return bAny;
}

float AWindwardSimulation::GetNightShortfallKWh(int32 BuildingId) const
{
	const FWindwardBuilding* Coal = FindBuilding(BuildingId);
	if (!Coal || Coal->NetworkId == INDEX_NONE)
	{
		return 0.0f;
	}
	// Only what shares a network with the plant loses its coal power, and only that can replace it.
	float UseKW = 0.0f, WindKW = 0.0f, StoredKWh = 0.0f;
	float LightsKW = NetworkStreetlights.IsValidIndex(Coal->NetworkId) ? NetworkStreetlights[Coal->NetworkId] * StreetlightKW : 0.0f;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.NetworkId == Coal->NetworkId)
		{
			UseKW += PowerUse(B);
			LightsKW += HomeLightingUse(B);
			WindKW += OutputNow(B, 0.0f, static_cast<float>(WindFactors.X));
			StoredKWh += GetBatteryCapacityKWh(B);
		}
	}
	float MissingKWh = -StoredKWh;
	for (int32 Hour = 0; Hour < 24; ++Hour)
	{
		if (!IsDaylight(Hour))
		{
			MissingKWh += UseKW + (IsEvening(Hour) ? LightsKW : 0.0f) - WindKW;
		}
	}
	return FMath::Max(0.0f, MissingKWh);
}

bool AWindwardSimulation::CanOpenRetraining(FText& OutReason) const
{
	if (bGameOver)
	{
		OutReason = LOCTEXT("RetrainGameOver", "The game is over.");
		return false;
	}
	if (bRetrainingOpen)
	{
		OutReason = LOCTEXT("RetrainOpen", "The centre is already open.");
		return false;
	}
	if (!Buildings.ContainsByPredicate([](const FWindwardBuilding& B) { return B.Data && B.Data->Role == EWindwardRole::CoalPlant && B.CoalStage != EWindwardCoalStage::Open; }))
	{
		OutReason = LOCTEXT("RetrainAnnounceFirst", "Announce the closure first.");
		return false;
	}
	if (Retrained >= RetrainedMax)
	{
		OutReason = LOCTEXT("RetrainDone", "Everyone is retrained.");
		return false;
	}
	if (Metrics.Money < RetrainingOpenCost)
	{
		OutReason = LOCTEXT("RetrainNoMoney", "Not enough money.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::OpenRetraining()
{
	FText Reason;
	if (!CanOpenRetraining(Reason) || !TrySpend(RetrainingOpenCost, TEXT("RetrainingOpened"), LOCTEXT("LedgerRetrainingOpened", "Retraining centre opened")))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward retraining, month %d | not opened: %s"), CurrentLedger.Month, *Reason.ToString());
		return false;
	}
	bRetrainingOpen = true;
	UE_LOG(LogTemp, Display, TEXT("Windward retraining, month %d | centre opened"), CurrentLedger.Month);
	return true;
}

void AWindwardSimulation::StepRetraining()
{
	if (!bRetrainingOpen)
	{
		return;
	}
	Retrained = FMath::Min(RetrainedMax, Retrained + RetrainedPerMonth);
	if (Retrained >= RetrainedMax)
	{
		bRetrainingOpen = false;
		Say(TEXT("Technician"), *FString::Printf(TEXT("All %d of us have finished retraining, so the centre has closed. Now we need the jobs."), Retrained), NAME_None);
	}
}

// ============================================================ Districts

int32 AWindwardSimulation::GetDistrictAt(FIntPoint Cell) const
{
	return Districts.IndexOfByPredicate([&Cell](const FWindwardDistrictArea& D) { return D.Contains(Cell); });
}

float AWindwardSimulation::AverageOverPeople(float FWindwardDistrict::* Value) const
{
	float Sum = 0.0f, PlainSum = 0.0f;
	int32 People = 0;
	for (const FWindwardDistrict& D : DistrictStates)
	{
		Sum += D.*Value * D.People;
		PlainSum += D.*Value;
		People += D.People;
	}
	// Nobody left in town: every district counts the same.
	return People > 0 ? Sum / People : DistrictStates.Num() > 0 ? PlainSum / DistrictStates.Num() : 0.0f;
}

float AWindwardSimulation::GetAverageSupport() const { return AverageOverPeople(&FWindwardDistrict::Support); }
float AWindwardSimulation::GetAverageAwareness() const { return AverageOverPeople(&FWindwardDistrict::Awareness); }

void AWindwardSimulation::AddSupport(FIntPoint Cell, int32 Amount, const FText& Reason)
{
	const int32 District = GetDistrictAt(Cell);
	if (!DistrictStates.IsValidIndex(District))
	{
		UE_LOG(LogTemp, Warning, TEXT("Windward support, month %d | no district at (%d,%d), so %+d is lost: %s"), CurrentLedger.Month, Cell.X, Cell.Y, Amount, *Reason.ToString());
		return;
	}
	ChangeSupport(District, Amount, Reason);
}

void AWindwardSimulation::AddTownSupport(int32 Amount, const FText& Reason)
{
	for (int32 i = 0; i < DistrictStates.Num(); ++i)
	{
		ChangeSupport(i, Amount, Reason);
	}
}

void AWindwardSimulation::ChangeSupport(int32 DistrictIndex, int32 Amount, const FText& Reason)
{
	FWindwardDistrict& D = DistrictStates[DistrictIndex];
	const float Before = D.Support;
	D.Support = FMath::Clamp(Before + Amount, 0.0f, 100.0f);
	FWindwardSupportReason R;
	R.Reason = Reason;
	R.Change = D.Support - Before;
	R.Month = CurrentLedger.Month;
	D.Reasons.Insert(R, 0);
	D.Reasons.SetNum(FMath::Min(D.Reasons.Num(), FMath::Max(0, DistrictReasonsKept)));
	UE_LOG(LogTemp, Display, TEXT("Windward support, month %d | %s %.1f to %.1f: %s"), CurrentLedger.Month,
		*Districts[DistrictIndex].Name.ToString(), Before, D.Support, *Reason.ToString());
}

TArray<AWindwardSimulation::FSupportFactor> AWindwardSimulation::GetSupportFactors(int32 DistrictIndex) const
{
	int32 Homes = 0, Poor = 0;
	bool bCommunity = false, bDeveloper = false;
	// Per household, like the bills: a flat block holds several.
	for (const FWindwardBuilding& B : Buildings)
	{
		if (!B.IsBuilt() || GetDistrictAt(B.Origin) != DistrictIndex)
		{
			continue;
		}
		if (B.Data->Role == EWindwardRole::Home && B.bLivedIn)
		{
			const int32 Count = GetHouseholds(B);
			Homes += Count;
			Poor += B.bEnergyPoor ? Count : 0;
		}
		else if (B.Data->Role == EWindwardRole::Wind || B.Data->Role == EWindwardRole::Solar)
		{
			bCommunity |= B.Owner == EWindwardOwner::Community;
			bDeveloper |= B.Owner == EWindwardOwner::Developer;
		}
	}
	TArray<FSupportFactor> Factors;
	if (Homes > 0 && 100.0f * Poor / Homes > SupportEnergyPoorAbovePercent)
	{
		Factors.Add({ LOCTEXT("HBills", "High energy bills"), -SupportEnergyPoorPenalty });
	}
	const float UnemployedOver = 100.0f - Metrics.JobsPercent - SupportUnemploymentAbovePercent;
	if (UnemployedOver > 0.0f)
	{
		Factors.Add({ LOCTEXT("HJobs", "Too few jobs in town"), -UnemployedOver * SupportPerUnemployedPercent });
	}
	if (bCommunity)
	{
		Factors.Add({ LOCTEXT("SupportOwnPower", "Our own power plant"), SupportCommunityGenerator });
	}
	if (bDeveloper)
	{
		Factors.Add({ LOCTEXT("SupportDeveloperPower", "Developer's power plant"), SupportDeveloperGenerator });
	}
	return Factors;
}

FText AWindwardSimulation::FindMainConcern(int32 DistrictIndex) const
{
	// Add up by name, so bills and jobs count once although they lower both Happiness and Support.
	TArray<FSupportFactor> Totals = GetSupportFactors(DistrictIndex);
	const int32 Homes = DistrictStates[DistrictIndex].Homes;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.Data->Role != EWindwardRole::Home || !B.bLivedIn || !B.IsBuilt() || GetDistrictAt(B.Origin) != DistrictIndex)
		{
			continue;
		}
		for (const FWindwardHappinessFactor& F : B.HappinessFactors)
		{
			FSupportFactor* Total = Totals.FindByPredicate([&F](const FSupportFactor& T) { return T.Reason.EqualTo(F.Reason); });
			if (!Total)
			{
				Total = &Totals.Add_GetRef({ F.Reason, 0.0f });
			}
			Total->Amount += static_cast<float>(F.Amount) / FMath::Max(1, Homes);
		}
	}
	const FSupportFactor* Worst = nullptr;
	for (const FSupportFactor& T : Totals)
	{
		if (T.Amount < 0.0f && (!Worst || T.Amount < Worst->Amount))
		{
			Worst = &T;
		}
	}
	return Worst ? Worst->Reason : LOCTEXT("ConcernNone", "Nothing big");
}

void AWindwardSimulation::StepDistricts()
{
	// Happiness as counted for this month, before families move.
	TArray<float> HappySum;
	TArray<int32> Homes;
	HappySum.SetNumZeroed(DistrictStates.Num());
	Homes.SetNumZeroed(DistrictStates.Num());
	for (const FWindwardBuilding& B : Buildings)
	{
		const int32 District = B.Data->Role == EWindwardRole::Home && B.bLivedIn && B.IsBuilt() ? GetDistrictAt(B.Origin) : INDEX_NONE;
		if (DistrictStates.IsValidIndex(District))
		{
			HappySum[District] += B.Happiness;
			++Homes[District];
		}
	}
	FString Log;
	for (int32 i = 0; i < DistrictStates.Num(); ++i)
	{
		float Target = Homes[i] > 0 ? HappySum[i] / Homes[i] : Metrics.Happiness;
		FString Parts = FString::Printf(TEXT("happiness %.1f"), Target);
		for (const FSupportFactor& F : GetSupportFactors(i))
		{
			Target += F.Amount;
			Parts += FString::Printf(TEXT(", %s %+.1f"), *F.Reason.ToString(), F.Amount);
		}
		FWindwardDistrict& D = DistrictStates[i];
		D.Support = FMath::Clamp(D.Support + (Target - D.Support) * SupportMovePart, 0.0f, 100.0f);
		Log += FString::Printf(TEXT(" | %s: %d homes, Support %.2f to target %.1f (%s), Awareness %.0f"),
			*Districts[i].Name.ToString(), Homes[i], D.Support, Target, *Parts, D.Awareness);
		// Kept now, because this month's blackouts are forgotten before an election is held.
		D.MonthConcern = FindMainConcern(i);
	}
	UE_LOG(LogTemp, Display, TEXT("Windward districts, month %d%s"), LedgerHistory.Num() > 0 ? LedgerHistory.Last().Month : 0, *Log);
}

// ============================================================ Election and opposition

static FWindwardOppositionCause MakeCause(const FText& Name, bool bActive)
{
	FWindwardOppositionCause C;
	C.Name = Name;
	C.bActive = bActive;
	return C;
}

TArray<FWindwardOppositionCause> AWindwardSimulation::GetOppositionCauses() const
{
	return {
		MakeCause(LOCTEXT("OppBlackout", "Blackout in the last 12 months"), BlackoutMonths.Contains(true) || MonthBlackoutHours > 0),
		MakeCause(FText::Format(LOCTEXT("OppPoor", "Over {0}% of homes energy poor"), FMath::RoundToInt(OppositionEnergyPoorAbovePercent)),
			Metrics.EnergyPoorPercent > OppositionEnergyPoorAbovePercent),
		MakeCause(FText::Format(LOCTEXT("OppJobs", "Unemployment above {0}%"), FMath::RoundToInt(OppositionUnemploymentAbovePercent)),
			100.0f - Metrics.JobsPercent > OppositionUnemploymentAbovePercent),
	};
}

TArray<FWindwardOppositionCause> AWindwardSimulation::GetGreenTideCauses() const
{
	bool bOpen = false, bAnnounced = false, bLate = false;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.Data && B.Data->Role == EWindwardRole::CoalPlant && B.IsCoalRunning())
		{
			const bool bThisOpen = B.CoalStage == EWindwardCoalStage::Open;
			bOpen |= bThisOpen;
			bAnnounced |= !bThisOpen;
			bLate |= !bThisOpen && CurrentLedger.Month - B.CoalAnnouncedMonth > GreenTideCoalNoticeMonths;
		}
	}
	return {
		// One cause; the name says which half of it matters now.
		MakeCause(bAnnounced && !bOpen ? FText::Format(LOCTEXT("TideCoalLate", "Coal open {0} months after announcing"), GreenTideCoalNoticeMonths)
			: LOCTEXT("TideCoalOpen", "Coal plant open, no closure announced"), bOpen || bLate),
		MakeCause(LOCTEXT("TideOffer", "Wrenhallow accepted without a check"),
			AcceptedOffers.Contains(GreenTideOffer) && !CheckedOffers.Contains(GreenTideOffer) && CurrentLedger.Month > GreenTideOfferAfterMonth),
		MakeCause(FText::Format(LOCTEXT("TideClean", "Under {0}% clean power over a year"), FMath::RoundToInt(GreenTideCleanBelowPercent)),
			AverageCleanPercent(12) < GreenTideCleanBelowPercent),
	};
}

float AWindwardSimulation::NextGroupStrength(const TCHAR* LogName, float Strength, const TArray<FWindwardOppositionCause>& Causes, float Growth, float Decline, float Max) const
{
	int32 Active = 0;
	FString Log;
	for (const FWindwardOppositionCause& C : Causes)
	{
		Active += C.bActive ? 1 : 0;
		Log += C.bActive ? FString::Printf(TEXT(" | %s"), *C.Name.ToString()) : FString();
	}
	const float Next = FMath::Clamp(Strength + (Active > 0 ? Active * Growth : -Decline), 0.0f, Max);
	UE_LOG(LogTemp, Display, TEXT("Windward %s, month %d | strength %.2f%s"), LogName, CurrentLedger.Month - 1, Next, *Log);
	return Next;
}

void AWindwardSimulation::StepOpposition()
{
	// The ledger already shows the month that starts now.
	if (CurrentLedger.Month - 1 >= OppositionFromMonth)
	{
		Opposition = NextGroupStrength(TEXT("opposition"), Opposition, GetOppositionCauses(), OppositionGrowth, OppositionDecline, OppositionMax);
		if (Opposition > OppositionWarnAbove)
		{
			Say(*OppositionName.ToString(), TEXT("More and more people agree with us. This council has forgotten who keeps the island running."), TEXT("OppositionStrong"));
		}
	}
	if (CurrentLedger.Month >= OppositionFromMonth)
	{
		Say(*OppositionName.ToString(), TEXT("Our campaign starts today. We will count every blackout, every unpaid bill and every lost job until the election."), TEXT("OppositionStarts"));
	}
}

void AWindwardSimulation::StepGreenTide()
{
	if (CurrentLedger.Month - 1 >= GreenTideFromMonth)
	{
		GreenTide = NextGroupStrength(TEXT("Green Tide"), GreenTide, GetGreenTideCauses(), GreenTideGrowth, GreenTideDecline, GreenTideMax);
		if (GreenTide > GreenTideWarnAbove)
		{
			Say(*GreenTideName.ToString(), TEXT("The square was full today. Windward wants clean power, not more excuses, and we will remember that at the election."), TEXT("GreenTideStrong"));
		}
	}
	if (CurrentLedger.Month >= GreenTideFromMonth && GetGreenTideCauses().ContainsByPredicate([](const FWindwardOppositionCause& C) { return C.bActive; }))
	{
		Say(*GreenTideName.ToString(), TEXT("Our campaign starts today. We want an end date for coal, clean power for most of the island and honest deals with companies."), TEXT("GreenTideStarts"));
	}
}

TArray<FWindwardDistrictVote> AWindwardSimulation::GetVotes() const
{
	float PromisePoints = 0.0f;
	for (const FWindwardPromise& P : Promises)
	{
		PromisePoints += GetPromisePoints(P);
	}
	TArray<FWindwardDistrictVote> Votes;
	for (int32 i = 0; i < DistrictStates.Num(); ++i)
	{
		const FWindwardDistrict& D = DistrictStates[i];
		FWindwardDistrictVote& V = Votes.AddDefaulted_GetRef();
		V.Name = Districts[i].Name;
		V.Vote = FMath::Clamp(D.Support + PromisePoints - Opposition - GreenTide, 0.0f, 100.0f);
		V.People = D.People;
		V.Concern = D.People > 0 ? D.MonthConcern : LOCTEXT("ConcernEmpty", "Nobody lives here");
	}
	return Votes;
}

float AWindwardSimulation::GetApproval() const
{
	float Sum = 0.0f;
	int32 People = 0;
	for (const FWindwardDistrictVote& V : GetVotes())
	{
		Sum += V.Vote * V.People;
		People += V.People;
	}
	return People > 0 ? Sum / People : 0.0f;
}

bool AWindwardSimulation::BeginPromiseChoice()
{
	bChoosingPromises = !bTermStarted && !bGameOver && TotalHours == StartHour;
	return bChoosingPromises;
}

const FWindwardPromiseInfo* AWindwardSimulation::FindPromiseInfo(FName Id) const
{
	return PromiseTable.FindByPredicate([Id](const FWindwardPromiseInfo& P) { return P.Id == Id; });
}

bool AWindwardSimulation::CanPickPromise(FName Id, FText& OutReason) const
{
	const FWindwardPromiseInfo* Info = FindPromiseInfo(Id);
	if (!Info)
	{
		OutReason = LOCTEXT("PromiseNone", "No such promise.");
		return false;
	}
	if (!bChoosingPromises)
	{
		OutReason = LOCTEXT("PromiseLate", "Only at the start of a game.");
		return false;
	}
	if (Info->Rule == EWindwardPromiseRule::FloodProof && !GetComingFlood())
	{
		OutReason = LOCTEXT("PromiseNoFlood", "No flood in this game.");
		return false;
	}
	for (const FWindwardPromise& P : Promises)
	{
		if (P.Id == Id)
		{
			OutReason = LOCTEXT("PromisePicked", "Already picked.");
			return false;
		}
		const FWindwardPromiseInfo* Other = FindPromiseInfo(P.Id);
		if (Info->NotWith.Contains(P.Id) || (Other && Other->NotWith.Contains(Id)))
		{
			OutReason = FText::Format(LOCTEXT("PromiseClash", "Not together with {0}."), Other ? FText::Format(Other->Title, Other->Target) : FText::FromName(P.Id));
			return false;
		}
	}
	if (Promises.Num() >= MaxPromises)
	{
		OutReason = FText::Format(LOCTEXT("PromiseMax", "No more than {0} promises."), MaxPromises);
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::PickPromise(FName Id)
{
	FText Reason;
	if (!CanPickPromise(Id, Reason))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward promises | %s not picked: %s"), *Id.ToString(), *Reason.ToString());
		return false;
	}
	Promises.AddDefaulted_GetRef().Id = Id;
	return true;
}

void AWindwardSimulation::DropPromise(FName Id)
{
	if (bChoosingPromises)
	{
		Promises.RemoveAll([Id](const FWindwardPromise& P) { return P.Id == Id; });
	}
}

void AWindwardSimulation::StartTerm()
{
	if (bTermStarted)
	{
		return;
	}
	bChoosingPromises = false;
	bTermStarted = true;
	FString Picked;
	for (const FWindwardPromise& P : Promises)
	{
		Picked += TEXT(" ") + P.Id.ToString();
	}
	UE_LOG(LogTemp, Display, TEXT("Windward promises | term starts with%s"), Picked.IsEmpty() ? TEXT(" none") : *Picked);
}

float AWindwardSimulation::AverageBillOverYear() const
{
	float Sum = 0.0f;
	int32 Months = 0;
	for (float Bill : BillMonths)
	{
		Sum += Bill >= 0.0f ? Bill : 0.0f;
		Months += Bill >= 0.0f ? 1 : 0;
	}
	return Months > 0 ? Sum / Months : -1.0f;
}

int32 AWindwardSimulation::CoalJobsNow(const FWindwardBuilding& B) const
{
	return !B.IsCoalRunning() ? 0 : B.CoalStage == EWindwardCoalStage::BackupOnly ? FMath::Min(CoalBackupJobs, B.Data->Jobs) : B.Data->Jobs;
}

EWindwardPromiseState AWindwardSimulation::JudgePromise(const FWindwardPromiseInfo& Info, bool bAtElection) const
{
	const EWindwardPromiseState KeptSoFar = bAtElection ? EWindwardPromiseState::Kept : EWindwardPromiseState::Open;
	const EWindwardPromiseState NotYet = bAtElection ? EWindwardPromiseState::Broken : EWindwardPromiseState::Open;
	switch (Info.Rule)
	{
	case EWindwardPromiseRule::NoBlackouts:
		return PromiseBlackoutMonths > 0 ? EWindwardPromiseState::Broken : KeptSoFar;
	case EWindwardPromiseRule::LowBills:
	{
		// Without power there is no bill, so that must not count as cheap.
		int32 DarkMonths = 0;
		for (const bool bDarkMonth : BlackoutMonths)
		{
			DarkMonths += bDarkMonth ? 1 : 0;
		}
		if (bClimateEmergency || DarkMonths > Info.MaxBlackoutMonths)
		{
			return EWindwardPromiseState::Broken;
		}
		const float Bill = AverageBillOverYear();
		return Bill >= 0.0f && Bill <= Info.Target ? KeptSoFar : NotYet;
	}
	case EWindwardPromiseRule::KeepCoalJobs:
	{
		if (CurrentLedger.Month >= Info.BeforeMonth)
		{
			return EWindwardPromiseState::Kept;
		}
		int32 CoalJobs = 0;
		for (const FWindwardBuilding& B : Buildings)
		{
			CoalJobs += B.Data->Role == EWindwardRole::CoalPlant ? CoalJobsNow(B) : 0;
		}
		return CoalJobs < Info.Target ? EWindwardPromiseState::Broken : KeptSoFar;
	}
	case EWindwardPromiseRule::CleanPower:
		return AverageCleanPercent(12) >= Info.Target ? KeptSoFar : NotYet;
	case EWindwardPromiseRule::CloseCoal:
		// A climate emergency closes a plant that still runs by force. One the player already closed stays the player's.
		if (Buildings.ContainsByPredicate([](const FWindwardBuilding& B) { return B.bForcedClosed; }))
		{
			return EWindwardPromiseState::Broken;
		}
		return IsCoalClosedByTown() ? EWindwardPromiseState::Kept : NotYet;
	case EWindwardPromiseRule::ProtectDistrict:
		return DistrictsWithNewPower.Contains(Info.District) ? EWindwardPromiseState::Broken : KeptSoFar;
	case EWindwardPromiseRule::FloodProof:
		return bFlooded ? EWindwardPromiseState::Broken : AreDefencesFinished() ? EWindwardPromiseState::Kept : NotYet;
	default:
		return NotYet;
	}
}

void AWindwardSimulation::UpdatePromises(bool bAtElection)
{
	if (bGameOver)
	{
		return;
	}
	for (FWindwardPromise& P : Promises)
	{
		const FWindwardPromiseInfo* Info = FindPromiseInfo(P.Id);
		if (!Info || P.State == EWindwardPromiseState::Broken)
		{
			continue;
		}
		const EWindwardPromiseState NewState = JudgePromise(*Info, bAtElection);
		if (NewState != P.State)
		{
			P.State = NewState;
			Say(NewState == EWindwardPromiseState::Broken ? TEXT("Promise broken") : TEXT("Promise kept"), *FText::Format(Info->Title, Info->Target).ToString(), NAME_None);
		}
	}
}

float AWindwardSimulation::GetPromisePoints(const FWindwardPromise& Promise) const
{
	const FWindwardPromiseInfo* Info = FindPromiseInfo(Promise.Id);
	const EWindwardPromiseState Today = Promise.State == EWindwardPromiseState::Open && Info ? JudgePromise(*Info, true) : Promise.State;
	return Today == EWindwardPromiseState::Kept ? KeptPromisePoints : -BrokenPromisePoints;
}

FText AWindwardSimulation::GetPromiseProgress(FName Id) const
{
	const FWindwardPromiseInfo* Info = FindPromiseInfo(Id);
	if (Info && Info->Rule == EWindwardPromiseRule::LowBills && AverageBillOverYear() >= 0.0f)
	{
		return FText::FromString(FString::Printf(TEXT("now %.1f%%"), AverageBillOverYear()));
	}
	if (Info && Info->Rule == EWindwardPromiseRule::CleanPower)
	{
		// Rounded down, so it never shows the goal before it is reached.
		return FText::FromString(FString::Printf(TEXT("now %d%%"), FMath::FloorToInt(AverageCleanPercent(12))));
	}
	return FText::GetEmpty();
}

void AWindwardSimulation::HoldElection()
{
	UpdatePromises(true);
	Result.bElectionHeld = true;
	Result.Votes = GetVotes();
	Result.Approval = GetApproval();
	Result.bReelected = Result.Approval >= ReelectedAtApproval;
	Result.bWon = Result.bReelected && !bClimateEmergency;
	if (Result.bWon)
	{
		Result.Reason = LOCTEXT("Win", "The island voted for you, and Windward stayed within its carbon budget.");
	}
	else if (Result.bReelected)
	{
		Result.Reason = LOCTEXT("EmergencyNoWin", "The island voted for you, but the carbon budget ran out. After a climate emergency this is not a win.");
	}
	else
	{
		// Districts without voters come last, whatever their Support.
		TArray<FWindwardDistrictVote> Lowest = Result.Votes;
		Lowest.StableSort([](const FWindwardDistrictVote& A, const FWindwardDistrictVote& B)
		{
			return (A.People > 0) != (B.People > 0) ? A.People > 0 : A.Vote < B.Vote;
		});
		FString Lost;
		for (int32 i = 0; i < FMath::Min(2, Lowest.Num()); ++i)
		{
			Lost += FString::Printf(TEXT("%s%s (%s)"), i > 0 ? TEXT(" and ") : TEXT(""), *Lowest[i].Name.ToString(), *Lowest[i].Concern.ToString());
		}
		Result.Reason = FText::Format(LOCTEXT("VotedOut", "You were voted out. Lowest votes: {0}."), FText::FromString(Lost));
	}
	FString Log;
	for (const FWindwardDistrictVote& V : Result.Votes)
	{
		Log += FString::Printf(TEXT(" | %s %.2f (%d people, %s)"), *V.Name.ToString(), V.Vote, V.People, *V.Concern.ToString());
	}
	UE_LOG(LogTemp, Display, TEXT("Windward election | approval %.2f | opposition %.2f | Green Tide %.2f%s"), Result.Approval, Opposition, GreenTide, *Log);
}

bool AWindwardSimulation::CanActInDistrict(int32 DistrictIndex, int32 LastMonth, int32 Cost, FText& OutReason) const
{
	if (!DistrictStates.IsValidIndex(DistrictIndex))
	{
		OutReason = LOCTEXT("DistrictNone", "No such district.");
		return false;
	}
	if (bGameOver)
	{
		OutReason = LOCTEXT("DistrictGameOver", "The game is over.");
		return false;
	}
	const int32 MonthsLeft = LastMonth > 0 ? LastMonth + DistrictActionMonths - CurrentLedger.Month : 0;
	if (MonthsLeft > 0)
	{
		OutReason = FText::Format(LOCTEXT("DistrictWait", "Once every {0} months ({1} to go)."), DistrictActionMonths, MonthsLeft);
		return false;
	}
	if (Metrics.Money < Cost)
	{
		OutReason = LOCTEXT("DistrictNoMoney", "Not enough money.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::CanHoldMeeting(int32 DistrictIndex, FText& OutReason) const
{
	return CanActInDistrict(DistrictIndex, DistrictStates.IsValidIndex(DistrictIndex) ? DistrictStates[DistrictIndex].LastMeetingMonth : 0, MeetingCost, OutReason);
}

bool AWindwardSimulation::HoldMeeting(int32 DistrictIndex)
{
	FText Reason;
	if (!CanHoldMeeting(DistrictIndex, Reason) || !TrySpend(MeetingCost, TEXT("PublicMeetings"), LOCTEXT("LedgerMeetings", "Public meetings")))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward districts, month %d | no meeting in district %d: %s"), CurrentLedger.Month, DistrictIndex, *Reason.ToString());
		return false;
	}
	if (bEnvironmentDirty)
	{
		// The main concern comes from the homes' happiness as it is now.
		RecalculateEnvironment();
	}
	FWindwardDistrict& D = DistrictStates[DistrictIndex];
	D.LastMeetingMonth = CurrentLedger.Month;
	D.MainConcern = FindMainConcern(DistrictIndex);
	ChangeSupport(DistrictIndex, MeetingSupport, LOCTEXT("SupportMeeting", "Public meeting"));
	Say(TEXT("Public meeting"), *FString::Printf(TEXT("%s. Main concern: %s."), *Districts[DistrictIndex].Name.ToString(), *D.MainConcern.ToString()), NAME_None);
	return true;
}

bool AWindwardSimulation::CanRunCampaign(int32 DistrictIndex, FText& OutReason) const
{
	return CanActInDistrict(DistrictIndex, DistrictStates.IsValidIndex(DistrictIndex) ? DistrictStates[DistrictIndex].LastCampaignMonth : 0, CampaignCost, OutReason);
}

bool AWindwardSimulation::RunCampaign(int32 DistrictIndex)
{
	FText Reason;
	if (!CanRunCampaign(DistrictIndex, Reason) || !TrySpend(CampaignCost, TEXT("Campaigns"), LOCTEXT("LedgerCampaigns", "Information campaigns")))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward districts, month %d | no campaign in district %d: %s"), CurrentLedger.Month, DistrictIndex, *Reason.ToString());
		return false;
	}
	FWindwardDistrict& D = DistrictStates[DistrictIndex];
	D.LastCampaignMonth = CurrentLedger.Month;
	D.Awareness = FMath::Clamp(D.Awareness + CampaignAwareness, 0.0f, 100.0f);
	UE_LOG(LogTemp, Display, TEXT("Windward districts, month %d | campaign in %s, Awareness %.0f"), CurrentLedger.Month, *Districts[DistrictIndex].Name.ToString(), D.Awareness);
	return true;
}

// ============================================================ Story events

const FWindwardActiveEvent* AWindwardSimulation::FindActiveEvent(EWindwardEventType Type) const
{
	return ActiveEvents.FindByPredicate([this, Type](const FWindwardActiveEvent& A) { return A.Type == Type && A.LastMonth >= CurrentLedger.Month; });
}

float AWindwardSimulation::GetCoalMaxKW(const FWindwardBuilding& Plant) const
{
	const FWindwardActiveEvent* Boiler = FindActiveEvent(EWindwardEventType::BoilerFailure);
	return Boiler ? FMath::Clamp(Boiler->Amount, 0.0f, Plant.Data->MaxOutputKW) : Plant.Data->MaxOutputKW;
}

void AWindwardSimulation::StepEvents()
{
	const int32 Month = CurrentLedger.Month;
	const int32 Ended = ActiveEvents.RemoveAll([Month](const FWindwardActiveEvent& A) { return A.LastMonth < Month; });
	// The streetlights in Riverside come back on after a flood.
	bNetworkDirty |= Ended > 0;
	if (!bStoryEvents)
	{
		return;
	}
	for (int32 i = 0; i < StoryEvents.Num(); ++i)
	{
		const FWindwardStoryEvent& E = StoryEvents[i];
		if (!E.bEnabled || E.Month != Month)
		{
			continue;
		}
		if (E.Type == EWindwardEventType::Scandal && (!AcceptedOffers.Contains(E.Offer) || CheckedOffers.Contains(E.Offer)))
		{
			UE_LOG(LogTemp, Display, TEXT("Windward event, month %d | %s: nothing to report"), Month, *E.Id.ToString());
			continue;
		}
		bool bHasFreeButton = false;
		for (int32 Button = 0; Button < FMath::Min(E.Buttons.Num(), MaxEventButtons); ++Button)
		{
			bHasFreeButton |= GetEventButtonCost(E.Buttons[Button]) <= 0;
		}
		if (bHasFreeButton)
		{
			EventQueue.AddDefaulted_GetRef().Event = i;
			UE_LOG(LogTemp, Display, TEXT("Windward event, month %d | %s: card"), Month, *E.Id.ToString());
			if (E.Type == EWindwardEventType::Offer)
			{
				GiveNotes(EWindwardNoteTrigger::InvestorOffer);
			}
			continue;
		}
		if (E.Buttons.Num() > 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("Windward event %s has no free button, so it starts without a card."), *E.Id.ToString());
		}
		if (E.Type != EWindwardEventType::Flood || !AreDefencesFinished())
		{
			Say(*E.Title.ToString(), *E.Text.ToString(), NAME_None);
		}
		StartEvent(E, E.Months);
	}
	if (const FWindwardStoryEvent* Flood = GetComingFlood(); Flood && IsEventForecast(*Flood))
	{
		GiveNotes(EWindwardNoteTrigger::FloodForecast);
	}
	if (bAnswerEvents)
	{
		AnswerEvents();
	}
}

void AWindwardSimulation::StartEvent(const FWindwardStoryEvent& Event, int32 Months)
{
	if (Event.Type == EWindwardEventType::Message || Event.Type == EWindwardEventType::Petition || Event.Type == EWindwardEventType::Offer)
	{
		return;
	}
	if (Event.Type == EWindwardEventType::Flood)
	{
		if (AreDefencesFinished())
		{
			Say(*Event.Title.ToString(), *FString::Printf(TEXT("The river rose, but the defences held. %s stayed dry."), *RiversideName.ToString()), NAME_None);
			return;
		}
		bFlooded = true;
		bNetworkDirty = true;
		// The town has to pay this even if it has to go into debt.
		AddLedger(TEXT("FloodRepairs"), LOCTEXT("LedgerFlood", "Flood repairs"), -Event.Cost, true);
		TSet<int32> Hit;
		for (int32 Y = RiversideMinCell.Y; Y <= RiversideMaxCell.Y; ++Y)
		{
			for (int32 X = RiversideMinCell.X; X <= RiversideMaxCell.X; ++X)
			{
				const int32 District = InBounds(FIntPoint(X, Y)) ? GetDistrictAt(FIntPoint(X, Y)) : INDEX_NONE;
				if (District != INDEX_NONE && !Hit.Contains(District))
				{
					Hit.Add(District);
					AddSupport(FIntPoint(X, Y), Event.Support, Event.Title);
				}
			}
		}
	}
	if (Event.Type == EWindwardEventType::Scandal)
	{
		AddTownSupport(Event.Support, Event.Title);
	}
	FWindwardActiveEvent& A = ActiveEvents.AddDefaulted_GetRef();
	A.Type = Event.Type;
	A.Title = Event.Title;
	A.LastMonth = CurrentLedger.Month + FMath::Max(1, Months) - 1;
	A.Amount = Event.Amount;
	A.District = Event.District;
	UE_LOG(LogTemp, Display, TEXT("Windward event, month %d | %s: until the end of month %d"), CurrentLedger.Month, *Event.Id.ToString(), A.LastMonth);
}

bool AWindwardSimulation::CanPickEventButton(int32 Button, FText& OutReason) const
{
	const FWindwardStoryEvent* E = GetOpenEvent();
	if (!E || Button >= MaxEventButtons || !E->Buttons.IsValidIndex(Button))
	{
		OutReason = LOCTEXT("EventNoButton", "No such choice.");
		return false;
	}
	if (E->Buttons[Button].bBuildsDefences)
	{
		return CanBuildDefences(OutReason);
	}
	if (E->Buttons[Button].Action == EWindwardButtonAction::HoldMeeting)
	{
		const FWindwardBuilding* Project = FindBuilding(EventQueue[0].BuildingId);
		return CanHoldMeeting(Project ? GetDistrictAt(Project->Origin) : INDEX_NONE, OutReason);
	}
	if (!IsEventButtonShown(Button))
	{
		OutReason = LOCTEXT("EventChecked", "Already checked.");
		return false;
	}
	if (E->Buttons[Button].Action == EWindwardButtonAction::AcceptOffer)
	{
		FIntPoint Origin;
		TArray<FIntPoint> Road;
		if (!FindOfferSite(*E, Origin, Road, OutReason))
		{
			return false;
		}
	}
	const int32 Cost = E->Buttons[Button].Cost;
	if (Cost > 0 && Metrics.Money < Cost)
	{
		OutReason = LOCTEXT("EventNoMoney", "Not enough money.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::PickEventButton(int32 Button)
{
	FText Reason;
	if (!CanPickEventButton(Button, Reason))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward event, month %d | button %d not picked: %s"), CurrentLedger.Month, Button + 1, *Reason.ToString());
		return false;
	}
	const FWindwardCard Card = EventQueue[0];
	const FWindwardStoryEvent& E = StoryEvents[Card.Event];
	if (E.Buttons[Button].Action == EWindwardButtonAction::CheckClaim)
	{
		// The card stays open, now with the real figure.
		TrySpend(E.Buttons[Button].Cost, TEXT("ClaimChecks"), LOCTEXT("LedgerClaims", "Claims checked"));
		EventQueue[0].bChecked = true;
		CheckedOffers.AddUnique(E.Id);
		for (FWindwardDistrict& D : DistrictStates)
		{
			D.Awareness = FMath::Clamp(D.Awareness + ClaimCheckAwareness, 0.0f, 100.0f);
		}
		UE_LOG(LogTemp, Display, TEXT("Windward event, month %d | %s: claim %.0f kW, really %.0f kW, average Awareness %.1f"), CurrentLedger.Month, *E.Id.ToString(), E.ClaimKW, E.RealKW, GetAverageAwareness());
		return true;
	}
	EventQueue.RemoveAt(0);
	const FWindwardEventButton& B = E.Buttons[Button];
	UE_LOG(LogTemp, Display, TEXT("Windward event, month %d | %s: picked \"%s\""), CurrentLedger.Month, *E.Id.ToString(), *FText::Format(B.Label, GetEventButtonCost(B)).ToString());
	if (B.bBuildsDefences)
	{
		BuildDefences();
	}
	else if (B.Action != EWindwardButtonAction::HoldMeeting && B.Cost > 0)
	{
		TrySpend(B.Cost, E.Id, E.Title);
	}
	if (B.Action == EWindwardButtonAction::AcceptOffer)
	{
		FIntPoint Origin;
		TArray<FIntPoint> Road;
		if (FindOfferSite(E, Origin, Road, Reason))
		{
			AcceptedOffers.AddUnique(E.Id);
			PlaceUnchecked(E.Building.LoadSynchronous(), Origin, false, true, true, EWindwardOwner::Developer, &E, Road);
			UE_LOG(LogTemp, Display, TEXT("Windward event, month %d | %s: site at (%d,%d), %.0f kW, %d cells of its own road"), CurrentLedger.Month, *E.Id.ToString(), Origin.X, Origin.Y, E.RealKW, Road.Num());
		}
	}
	if (FWindwardBuilding* Project = FindBuilding(Card.BuildingId))
	{
		switch (B.Action)
		{
		case EWindwardButtonAction::HoldMeeting:
			HoldMeeting(GetDistrictAt(Project->Origin));
			Project->ConsultationHoursLeft = FMath::Max(1, ConsultationMonths) * HoursPerMonth();
			break;
		case EWindwardButtonAction::SmallerDesign:
			Project->MaxOutputKW *= 1.0f - SmallerDesignOutputCut;
			Project->NoisePenalty = FMath::RoundToInt(Project->NoisePenalty * (1.0f - SmallerDesignNoiseCut));
			ApproveProject(*Project, false);
			break;
		case EWindwardButtonAction::PushThrough:
			AddSupport(Project->Origin, PushThroughSupport, LOCTEXT("SupportPushed", "Project pushed through"));
			ApproveProject(*Project, NextRandom() < ProtestChance);
			break;
		default:
			break;
		}
	}
	StartEvent(E, B.Months > 0 ? B.Months : E.Months);
	return true;
}

void AWindwardSimulation::CloseYearCard()
{
	bYearCardOpen = false;
}

void AWindwardSimulation::AnswerEvents()
{
	CloseYearCard();
	while (const FWindwardStoryEvent* E = GetOpenEvent())
	{
		const int32* Planned = EventChoices.Find(E->Id);
		const int32 Default = bPickLastButton ? FMath::Min(E->Buttons.Num(), MaxEventButtons) - 1 : E->TestButton;
		if (PickEventButton(Planned ? *Planned : Default))
		{
			continue;
		}
		// Too expensive or not allowed now: take the first free button that works.
		int32 Free = INDEX_NONE;
		for (int32 i = 0; i < E->Buttons.Num() && Free == INDEX_NONE; ++i)
		{
			FText Why;
			Free = GetEventButtonCost(E->Buttons[i]) <= 0 && CanPickEventButton(i, Why) ? i : INDEX_NONE;
		}
		if (Free == INDEX_NONE || !PickEventButton(Free))
		{
			UE_LOG(LogTemp, Error, TEXT("Windward event %s: no button can be picked, so the card is closed."), *E->Id.ToString());
			EventQueue.RemoveAt(0);
		}
	}
}

FText AWindwardSimulation::GetOpenCardText() const
{
	const FWindwardStoryEvent* E = GetOpenEvent();
	if (!E)
	{
		return FText::GetEmpty();
	}
	if (const FWindwardBuilding* Project = FindBuilding(EventQueue[0].BuildingId))
	{
		const int32 District = GetDistrictAt(Project->Origin);
		const bool bDistrict = DistrictStates.IsValidIndex(District);
		return FText::FromString(FString::Format(*E->Text.ToString(), {
			Project->Data->DisplayName.ToString().ToLower(), bDistrict ? Districts[District].Name.ToString() : FString(), bDistrict ? FMath::FloorToInt(DistrictStates[District].Support) : 0,
			FMath::CeilToInt(ConsultationMinSupport), FMath::RoundToInt(SmallerDesignOutputCut * 100.0f), FMath::RoundToInt(SmallerDesignNoiseCut * 100.0f),
			FMath::Abs(PushThroughSupport), FMath::RoundToInt(ProtestChance * 100.0f), ProtestMonths }));
	}
	if (E->Type == EWindwardEventType::Offer)
	{
		const FString Text = EventQueue[0].bChecked ? E->Text.ToString() + TEXT(" ") + E->CheckedText.ToString() : E->Text.ToString();
		return FText::FromString(FString::Format(*Text, { FMath::RoundToInt(E->ClaimKW), FMath::RoundToInt(E->RealKW) }));
	}
	return E->Text;
}

FText AWindwardSimulation::GetOpenCardWarning() const
{
	const FWindwardStoryEvent* E = GetOpenEvent();
	if (!E || E->Type != EWindwardEventType::Offer)
	{
		return FText::GetEmpty();
	}
	for (const FWindwardPromise& P : Promises)
	{
		const FWindwardPromiseInfo* Info = FindPromiseInfo(P.Id);
		if (Info && Info->Rule == EWindwardPromiseRule::ProtectDistrict && Info->District == E->District && P.State != EWindwardPromiseState::Broken)
		{
			return FText::Format(LOCTEXT("OfferPromise", "Careful: your promise \"{0}\" breaks when building starts."), FText::Format(Info->Title, Info->Target));
		}
	}
	return FText::GetEmpty();
}

bool AWindwardSimulation::IsEventButtonShown(int32 Button) const
{
	const FWindwardStoryEvent* E = GetOpenEvent();
	return E && Button < MaxEventButtons && E->Buttons.IsValidIndex(Button) && !(EventQueue[0].bChecked && E->Buttons[Button].Action == EWindwardButtonAction::CheckClaim);
}

bool AWindwardSimulation::FindOfferSite(const FWindwardStoryEvent& Offer, FIntPoint& OutOrigin, TArray<FIntPoint>& OutRoad, FText& OutReason) const
{
	OutRoad.Reset();
	const UWindwardBuildingData* Data = Offer.Building.LoadSynchronous();
	if (!Data)
	{
		OutReason = LOCTEXT("OfferNoData", "This building does not exist.");
		return false;
	}
	const FIntPoint Size = Data->Footprint;
	auto Fits = [&](const FIntPoint& Origin)
	{
		for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
		{
			for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
			{
				const int32 District = GetDistrictAt(FIntPoint(X, Y));
				if ((Offer.District >= 0 && District != Offer.District) || (Offer.AvoidDistrict >= 0 && District == Offer.AvoidDistrict))
				{
					return false;
				}
			}
		}
		FText Why;
		return IsSiteFree(Origin, Size, Why);
	};

	if (Offer.bBuildsRoad)
	{
		if (!HasRoad(Offer.RoadFrom) || !Districts.IsValidIndex(Offer.District))
		{
			OutReason = LOCTEXT("OfferNoStart", "The road it starts from is gone.");
			return false;
		}
		OutRoad.Add(Offer.RoadFrom);
		for (FIntPoint C(Offer.RoadFrom.X, Offer.RoadFrom.Y - 1); C.Y >= Districts[Offer.District].MinCell.Y; --C.Y)
		{
			if (!IsBuildable(C) || CellBuilding.Get(C) != INDEX_NONE)
			{
				break;
			}
			OutRoad.Add(C);
			// The first spot on either side that touches the end of the road.
			for (int32 Back = 0; Back < Size.Y; ++Back)
			{
				for (const int32 X : { C.X + 1, C.X - Size.X })
				{
					if (Fits(FIntPoint(X, C.Y - Back)))
					{
						OutOrigin = FIntPoint(X, C.Y - Back);
						return true;
					}
				}
			}
		}
		OutReason = LOCTEXT("OfferNoRoute", "No free way for its road.");
		return false;
	}

	// Beside a powered road: the lowest free spot, on land without a zone if there is any.
	bool bFound = false, bBestZoned = false;
	for (const TPair<FIntPoint, uint8>& P : RoadLayer.Cells)
	{
		const FIntPoint R = P.Key;
		if (!P.Value || !HasPowerLine(R) || !IsCellPowered(R))
		{
			continue;
		}
		TArray<FIntPoint> Spots;
		for (int32 Back = 0; Back < Size.Y; ++Back)
		{
			Spots.Add(FIntPoint(R.X + 1, R.Y - Back));
			Spots.Add(FIntPoint(R.X - Size.X, R.Y - Back));
		}
		for (int32 Back = 0; Back < Size.X; ++Back)
		{
			Spots.Add(FIntPoint(R.X - Back, R.Y + 1));
			Spots.Add(FIntPoint(R.X - Back, R.Y - Size.Y));
		}
		for (const FIntPoint& Spot : Spots)
		{
			if (!Fits(Spot))
			{
				continue;
			}
			bool bZoned = false;
			for (int32 Y = Spot.Y; Y < Spot.Y + Size.Y; ++Y)
			{
				for (int32 X = Spot.X; X < Spot.X + Size.X; ++X)
				{
					bZoned |= ZoneLayer.Get(FIntPoint(X, Y)) != 0;
				}
			}
			if (!bFound || (bZoned != bBestZoned ? bBestZoned : Spot.Y != OutOrigin.Y ? Spot.Y < OutOrigin.Y : Spot.X < OutOrigin.X))
			{
				bFound = true;
				bBestZoned = bZoned;
				OutOrigin = Spot;
			}
		}
	}
	OutReason = bFound ? FText::GetEmpty() : LOCTEXT("OfferNoRoom", "No room beside a powered road.");
	return bFound;
}

void AWindwardSimulation::GiveNotes(EWindwardNoteTrigger Trigger, float Value)
{
	if (bGameOver || (bTestCommandRuns && !bNotesInTestCommands))
	{
		return;
	}
	for (int32 i = 0; i < FieldNotes.Num(); ++i)
	{
		const FWindwardFieldNote& N = FieldNotes[i];
		if (N.Trigger == Trigger && Value > N.Amount && !Notes.ContainsByPredicate([i](const FWindwardNoteEntry& Entry) { return Entry.Row == i; }))
		{
			Notes.Add({ i, CurrentLedger.Month });
			UE_LOG(LogTemp, Display, TEXT("Windward field note, month %d, hour %d | %s"), CurrentLedger.Month, static_cast<int32>(TotalHours % 24), *N.Title.ToString());
		}
	}
}

void AWindwardSimulation::CloseNote()
{
	NotesClosed = FMath::Min(NotesClosed + 1, Notes.Num());
}

FText AWindwardSimulation::GetMonthHint() const
{
	const int32 Index = CurrentLedger.Month - 1;
	return !bGameOver && !bChoosingPromises && MonthHints.IsValidIndex(Index) ? MonthHints[Index] : FText::GetEmpty();
}

bool AWindwardSimulation::IsEventForecast(const FWindwardStoryEvent& Event) const
{
	return bStoryEvents && Event.bEnabled && Event.Month > CurrentLedger.Month && Event.ShownFromMonth > 0 && CurrentLedger.Month >= Event.ShownFromMonth;
}

bool AWindwardSimulation::SetEventMonth(FName Id, int32 Month)
{
	FWindwardStoryEvent* E = StoryEvents.FindByPredicate([Id](const FWindwardStoryEvent& Row) { return Row.Id == Id; });
	if (!E)
	{
		return false;
	}
	E->Month = FMath::Max(0, Month);
	E->bEnabled = Month > 0;
	return true;
}

const FWindwardStoryEvent* AWindwardSimulation::GetComingFlood() const
{
	const FWindwardStoryEvent* Next = nullptr;
	for (const FWindwardStoryEvent& E : StoryEvents)
	{
		if (bStoryEvents && E.bEnabled && E.Type == EWindwardEventType::Flood && E.Month > CurrentLedger.Month && (!Next || E.Month < Next->Month))
		{
			Next = &E;
		}
	}
	return Next;
}

bool AWindwardSimulation::CanBuildDefences(FText& OutReason) const
{
	if (bGameOver)
	{
		OutReason = LOCTEXT("DefenceGameOver", "The game is over.");
		return false;
	}
	if (AreDefencesBought())
	{
		OutReason = AreDefencesFinished() ? LOCTEXT("DefenceDone", "Already finished.") : LOCTEXT("DefenceBusy", "Already being built.");
		return false;
	}
	const FWindwardStoryEvent* Flood = GetComingFlood();
	if (!Flood || !IsEventForecast(*Flood))
	{
		OutReason = LOCTEXT("DefenceNoFlood", "No flood is forecast.");
		return false;
	}
	// The flood comes in the first hour of its month.
	if (TotalHours + DefenceMonths * HoursPerMonth() > static_cast<int64>(Flood->Month - 1) * HoursPerMonth())
	{
		OutReason = FText::Format(LOCTEXT("DefenceLate", "Too late: they take {0} months."), DefenceMonths);
		return false;
	}
	if (Metrics.Money < DefenceCost)
	{
		OutReason = LOCTEXT("DefenceNoMoney", "Not enough money.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::BuildDefences()
{
	FText Reason;
	if (!CanBuildDefences(Reason) || !TrySpend(DefenceCost, TEXT("Defences"), LOCTEXT("LedgerDefences", "Flood defences")))
	{
		UE_LOG(LogTemp, Display, TEXT("Windward defences, month %d | not built: %s"), CurrentLedger.Month, *Reason.ToString());
		return false;
	}
	DefencesReadyAtHour = TotalHours + DefenceMonths * HoursPerMonth();
	UE_LOG(LogTemp, Display, TEXT("Windward defences, month %d | building starts, %d months"), CurrentLedger.Month, DefenceMonths);
	return true;
}

int32 AWindwardSimulation::GetDefenceMonthsLeft() const
{
	return AreDefencesBought() ? FMath::DivideAndRoundUp(static_cast<int32>(FMath::Max<int64>(0, DefencesReadyAtHour - TotalHours)), HoursPerMonth()) : 0;
}

bool AWindwardSimulation::IsUnderWater(const FWindwardBuilding& B) const
{
	return FindActiveEvent(EWindwardEventType::Flood)
		&& B.Origin.X <= RiversideMaxCell.X && B.Origin.X + B.Size.X > RiversideMinCell.X
		&& B.Origin.Y <= RiversideMaxCell.Y && B.Origin.Y + B.Size.Y > RiversideMinCell.Y;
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
		const float R = NextWeatherRandom();
		TodayWind = R < CalmDayChance ? EWindwardWind::Calm : R < 1.0f - StrongDayChance ? EWindwardWind::Medium : EWindwardWind::Strong;
		if (FindActiveEvent(EWindwardEventType::CalmSpell))
		{
			// The random numbers are still drawn, so the months after the calm spell keep their wind.
			TodayWind = EWindwardWind::Calm;
		}

		// Today's direction wobbles around the prevailing wind; the month's average sets the smoke plume.
		TodayWindTowardDegrees = PrevailingWindTowardDegrees + (NextWeatherRandom() * 2.0f - 1.0f) * DailyWindWobbleDegrees;
		const float Rad = FMath::DegreesToRadians(TodayWindTowardDegrees);
		MonthWindSum += FVector2D(FMath::Cos(Rad), FMath::Sin(Rad));
		MonthWindFactorSum += WindFactor();
		++MonthWindDays;
	}

	if (!IsDaylight(Hour) && IsDaylight((Hour + 23) % 24) && Buildings.ContainsByPredicate([](const FWindwardBuilding& B)
		{ return B.bRooftopSolar || (B.Data->Role == EWindwardRole::Solar && B.IsBuilt()); }))
	{
		GiveNotes(EWindwardNoteTrigger::SolarSunset);
	}

	const float Sun = IsDaylight(Hour) ? SolarDaylightFactor : 0.0f;
	const float WindF = WindFactor();
	const bool bEvening = IsEvening(Hour);
	auto UseNow = [this, bEvening](const FWindwardBuilding& B) { return UseAt(B, bEvening); };
	// The only place energy and CO2 are scaled up to a calendar month. Live kW and battery charge stay unscaled.
	const float Scale = MonthScale();

	struct FNet
	{
		float Clean = 0.0f;
		/** Part of Clean made by developers' generators. */
		float Developer = 0.0f;
		/** Buildings and streetlights. */
		float Demand = 0.0f;
		float Streetlights = 0.0f;
		TArray<int32> Sources;
		TArray<int32> Batteries;
		TArray<int32> Consumers;
		int32 Coal = INDEX_NONE;
	};
	TArray<FNet> Nets;
	Nets.SetNum(NetworkHasSource.Num());
	if (bEvening)
	{
		const FWindwardActiveEvent* Heat = FindActiveEvent(EWindwardEventType::Heatwave);
		for (int32 i = 0; i < Nets.Num(); ++i)
		{
			Nets[i].Streetlights = NetworkStreetlights[i] * StreetlightKW * (Heat ? 1.0f + Heat->Amount : 1.0f);
			Nets[i].Demand = Nets[i].Streetlights;
		}
	}

	float UnderWaterKW = 0.0f;
	bool bFloodBlackout = false;
	for (int32 i = 0; i < Buildings.Num(); ++i)
	{
		FWindwardBuilding& B = Buildings[i];
		B.bDark = false;
		if (B.Data->Role == EWindwardRole::Home && B.bLivedIn && B.IsBuilt())
		{
			// Wanted, also while it is dark: a blackout does not count as saving energy.
			B.MonthEnergyKWh += UseNow(B) * Scale;
			B.MonthStartEnergyKWh += (bEvening ? StartHouseholdEveningKW : StartHouseholdDayKW) * GetHouseholds(B) * Scale;
		}
		if (B.NetworkId == INDEX_NONE || !B.IsBuilt())
		{
			continue;
		}
		if (IsUnderWater(B))
		{
			// Cut off from the network, however much power there is.
			if (const float Use = UseNow(B); Use > 0.0f)
			{
				B.bDark = true;
				++B.BlackoutHoursThisMonth;
				UnderWaterKW += Use;
				bFloodBlackout |= B.bConnectedToPower || B.bEverPowered;
			}
			continue;
		}
		FNet& Net = Nets[B.NetworkId];
		const float Out = OutputNow(B, Sun, WindF);
		if (Out > 0.0f)
		{
			Net.Clean += Out;
			Net.Developer += B.GetPowerOwner() == EWindwardOwner::Developer ? Out : 0.0f;
			Net.Sources.Add(i);
		}
		if (GetBatteryCapacityKWh(B) > 0.0f)
		{
			Net.Batteries.Add(i);
		}
		if (B.Data->Role == EWindwardRole::CoalPlant && B.IsCoalRunning())
		{
			Net.Coal = i;
		}
		const float Use = UseNow(B);
		if (Use > 0.0f)
		{
			Net.Demand += Use;
			Net.Consumers.Add(i);
		}
	}

	float TotDemand = 0, TotClean = 0, TotBatt = 0, TotCoal = 0, TotShort = 0, TotLightsOff = 0, TotWaste = 0, BattStored = 0, BattCap = 0;
	bool bAnyBlackout = bFloodBlackout;
	/** A blackout because the town is short of power, but not through the boiler failure. */
	bool bOwnBlackout = false;
	const FWindwardActiveEvent* Boiler = FindActiveEvent(EWindwardEventType::BoilerFailure);
	auto GoesDarkFirst = [this, Boiler](const FWindwardBuilding& B) { return Boiler && GetDistrictAt(B.Origin) == Boiler->District; };

	for (FNet& Net : Nets)
	{
		const float CleanUsed = FMath::Min(Net.Clean, Net.Demand);
		float Remaining = Net.Demand - CleanUsed;
		float Spare = Net.Clean - CleanUsed;
		// Power is mixed on the network, so developers have the same share of what is used, stored and wasted.
		const float DeveloperShare = Net.Clean > 0.0f ? Net.Developer / Net.Clean : 0.0f;

		// Charge batteries with spare sun and wind.
		for (int32 BI : Net.Batteries)
		{
			FWindwardBuilding& Bat = Buildings[BI];
			const FBattery Spec = GetBattery(Bat);
			const float Eff = FMath::Max(Spec.Efficiency, 0.01f);
			const float Put = FMath::Min3(Spare, Spec.RateKW, (Spec.CapacityKWh - Bat.BatteryChargeKWh) / Eff);
			if (Put > 0.0f)
			{
				Bat.BatteryChargeKWh += Put * Eff;
				Bat.DeveloperChargeKWh += Put * Eff * DeveloperShare;
				Spare -= Put;
			}
			if (Bat.BatteryChargeKWh >= Spec.CapacityKWh - 0.01f)
			{
				GiveNotes(EWindwardNoteTrigger::BatteryFull);
			}
		}
		TotWaste += FMath::Max(0.0f, Spare);
		if (Spare > 0.01f && Net.Demand > 0.0f)
		{
			GiveNotes(EWindwardNoteTrigger::WastedPower);
		}

		// Batteries cover the gap first.
		float FromBatt = 0.0f;
		float DeveloperFromBatt = 0.0f;
		for (int32 BI : Net.Batteries)
		{
			FWindwardBuilding& Bat = Buildings[BI];
			const FBattery Spec = GetBattery(Bat);
			const float Take = FMath::Min3(Remaining, Spec.RateKW, Bat.BatteryChargeKWh);
			if (Take > 0.0f)
			{
				const float DeveloperTake = Take * Bat.DeveloperChargeKWh / Bat.BatteryChargeKWh;
				Bat.BatteryChargeKWh -= Take;
				Bat.DeveloperChargeKWh = FMath::Clamp(Bat.DeveloperChargeKWh - DeveloperTake, 0.0f, Bat.BatteryChargeKWh);
				DeveloperFromBatt += DeveloperTake;
				Remaining -= Take;
				FromBatt += Take;
			}
			BattStored += Bat.BatteryChargeKWh;
			BattCap += Spec.CapacityKWh;
		}

		// Coal fills whatever is still missing.
		float FromCoal = 0.0f;
		float LostToBoilerKW = 0.0f;
		if (Net.Coal != INDEX_NONE && Remaining > 0.0f)
		{
			const FWindwardBuilding& Coal = Buildings[Net.Coal];
			FromCoal = FMath::Min(Remaining, GetCoalMaxKW(Coal));
			LostToBoilerKW = FMath::Min(Remaining, Coal.Data->MaxOutputKW) - FromCoal;
			Remaining -= FromCoal;
			MonthCoalCO2 += FromCoal * Scale / 1000.0f * Coal.Data->CO2PerMWh;
		}

		// Streetlights go dark first. That is not a blackout.
		const float LightsOffKW = FMath::Clamp(Remaining, 0.0f, Net.Streetlights);
		Remaining -= LightsOffKW;
		TotLightsOff += LightsOffKW;

		// Blackout: darken consumers furthest from power until demand fits supply. In a boiler failure one district goes first.
		float DarkKW = 0.0f;
		if (Remaining > 0.01f)
		{
			const bool bBoilersFault = Remaining <= LostToBoilerKW + 0.01f;
			Net.Consumers.Sort([this, &GoesDarkFirst](int32 A, int32 B)
			{
				const bool bFirstA = GoesDarkFirst(Buildings[A]), bFirstB = GoesDarkFirst(Buildings[B]);
				return bFirstA != bFirstB ? bFirstA : Buildings[A].DistanceToSource > Buildings[B].DistanceToSource;
			});
			for (int32 CI : Net.Consumers)
			{
				if (DarkKW >= Remaining - 0.01f)
				{
					break;
				}
				FWindwardBuilding& C = Buildings[CI];
				C.bDark = true;
				++C.BlackoutHoursThisMonth;
				DarkKW += UseNow(C);
				// A blackout if its network has a source that falls short, or it lost power it once had.
				const bool bCounts = C.bConnectedToPower || C.bEverPowered;
				bAnyBlackout |= bCounts;
				bOwnBlackout |= bCounts && !bBoilersFault;
			}
			TotShort += Remaining;
		}
		// Power homes take from their own roof is not sold. They pay for the rest at this hour's price.
		float OwnRoofKW = 0.0f;
		for (int32 CI : Net.Consumers)
		{
			FWindwardBuilding& C = Buildings[CI];
			C.bEverPowered |= !C.bDark;
			C.PoweredHoursThisMonth += C.bDark ? 0 : 1;
			if (!C.bDark && C.Data->Role == EWindwardRole::Home)
			{
				const float Use = UseNow(C);
				const float FromRoof = FMath::Min(Use, OutputNow(C, Sun, WindF));
				OwnRoofKW += FromRoof;
				C.MonthBill += (Use - FromRoof) * Scale / 1000.0f * GetTariffPrice(Tariff);
			}
		}

		// CO2 saved: clean power used instead of coal, shared between the sources.
		if (CleanUsed > 0.0f && Net.Clean > 0.0f)
		{
			for (int32 SI : Net.Sources)
			{
				FWindwardBuilding& Src = Buildings[SI];
				const float Share = OutputNow(Src, Sun, WindF) / Net.Clean;
				Src.CO2SavedTonnes += CleanUsed * Share * Scale / 1000.0f * CoalReferenceCO2PerMWh;
			}
		}

		const float Served = FMath::Max(0.0f, Net.Demand - LightsOffKW - DarkKW);
		MonthDemandKWh += Net.Demand * Scale;
		MonthUsedKWh += Served * Scale;
		const float CleanDelivered = FMath::Min(Served, CleanUsed + FromBatt);
		MonthCleanKWh += CleanDelivered * Scale;
		MonthCoalKWh += FromCoal * Scale;
		// Developers are paid for their own power, so the town does not sell it.
		const float DeveloperKW = CleanDelivered > 0.0f
			? (CleanUsed * DeveloperShare + DeveloperFromBatt) * CleanDelivered / (CleanUsed + FromBatt) : 0.0f;
		const float SoldKWh = FMath::Max(0.0f, Served - OwnRoofKW - DeveloperKW) * Scale;
		MonthSoldKWh += SoldKWh;
		MonthSales += SoldKWh / 1000.0f * GetTariffPrice(Tariff);

		TotDemand += Net.Demand;
		TotClean += CleanUsed;
		TotBatt += FromBatt;
		TotCoal += FromCoal;
	}

	if (bAnyBlackout)
	{
		++MonthBlackoutHours;
	}
	bMonthPromiseBlackout |= bOwnBlackout || bFloodBlackout;
	if (bOwnBlackout)
	{
		GiveNotes(EWindwardNoteTrigger::Blackout);
	}

	// Wanted but not delivered.
	MonthDemandKWh += UnderWaterKW * Scale;
	TotDemand += UnderWaterKW;
	TotShort += UnderWaterKW;

	Metrics.DemandKW = TotDemand;
	Metrics.SunAndWindKW = TotClean;
	Metrics.FromBatteriesKW = TotBatt;
	Metrics.FromCoalKW = TotCoal;
	Metrics.ShortfallKW = TotShort;
	Metrics.StreetlightsOffKW = TotLightsOff;
	Metrics.WastedKW = TotWaste;
	Metrics.BatteryFill = BattCap > 0.0f ? BattStored / BattCap : -1.0f;

	++TotalHours;
	UpdateConstruction();
	RefreshMetrics();
	CheckCarbonBudget();
	UpdatePromises(false);
	CheckMilestones();
	OnHourPassed.Broadcast(Metrics);

	if (TotalHours % HoursPerMonth() == 0)
	{
		StepMonth();
	}
	// After the month end, so the Support it checks and the meeting it can lead to belong to the new month.
	StepConsultations();
}

// ============================================================ Simulation: month

void AWindwardSimulation::StepMonth()
{
	LastMonthCleanPercent = MonthUsedKWh > 0.0f ? MonthCleanKWh / MonthUsedKWh * 100.0f : LastMonthCleanPercent;
	CleanMonths.Add({ MonthCleanKWh, MonthUsedKWh });
	if (CleanMonths.Num() > 12)
	{
		CleanMonths.RemoveAt(0);
	}
	LastMonthCO2Rate = MonthCoalCO2 * 12.0f;
	BlackoutMonths.Add(MonthBlackoutHours > 0);
	PromiseBlackoutMonths += bMonthPromiseBlackout ? 1 : 0;
	if (BlackoutMonths.Num() > 12)
	{
		BlackoutMonths.RemoveAt(0);
	}

	UpdatePlumeFromMonth();
	RecalculateEnvironment();

	// ----- Money -----
	// The clock is already in the new month, so step back one hour: December still pays this year's price.
	const int64 EndedMonthHour = TotalHours - 1;
	const int32 HoursInEndedMonth = HoursSimulatedInMonthOf(EndedMonthHour);
	const int32 YearsIn = static_cast<int32>(EndedMonthHour / HoursPerMonth()) / 12;
	const FWindwardActiveEvent* FuelShock = FindActiveEvent(EWindwardEventType::FuelShock);
	const float FuelPrice = CoalFuelCostPerMWh * FMath::Pow(1.0f + FuelPriceRisePerYear, static_cast<float>(YearsIn)) * (FuelShock ? 1.0f + FuelShock->Amount : 1.0f);
	const int32 Tax = TaxPerEmployedWorker * Metrics.Employed;
	const float CoalFuel = MonthCoalKWh / 1000.0f * FuelPrice;
	float Business = 0.0f;
	float Upkeep = 0.0f;
	float Dividend = 0.0f;
	float Income = Tax + MonthSales;
	float Costs = CoalFuel;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.Data->MonthlyIncome > 0 && B.IsBuilt())
		{
			const float Lost = FMath::Min(1.0f, static_cast<float>(B.BlackoutHoursThisMonth) / HoursInEndedMonth);
			const float Earned = B.Data->MonthlyIncome * (1.0f - Lost);
			Income += Earned;
			Business += Earned;
		}
		const bool bTownPaysUpkeep = B.Owner == EWindwardOwner::Town || B.Owner == EWindwardOwner::Community;
		if (B.bPlayerBuilt && bTownPaysUpkeep && B.IsBuilt() && B.Data->Cost > 0)
		{
			Costs += B.Data->Cost / UpkeepDivisor;
			Upkeep += B.Data->Cost / UpkeepDivisor;
		}
		if (B.CoalStage == EWindwardCoalStage::Repurposed && B.IsBuilt())
		{
			// The battery on the old coal site is the town's.
			Costs += RepurposeCost / UpkeepDivisor;
			Upkeep += RepurposeCost / UpkeepDivisor;
		}
		// The clock already shows the new month, so a building finished in the month's last hour has not worked yet.
		if (B.SharesRaised > 0 && B.IsBuilt() && B.FinishedAtHour < TotalHours)
		{
			Dividend += B.SharesRaised * SharesDividendPerYear / 12.0f;
		}
	}
	const int32 MarketIncome = Metrics.Market != EWindwardMarketState::Empty ? HomesInMarketRing * MarketIncomePerHomeInRing : 0;
	Income += MarketIncome;
	const int32 LoanPaid = StepLoan();
	const int32 RetrainingCost = bRetrainingOpen ? RetrainingMonthlyCost : 0;
	Costs += LoanPaid + Dividend + RetrainingCost;
	Metrics.LastMonthNet = FMath::RoundToInt(Income - Costs);

	// Each line is rounded on its own, so the largest one takes any difference from the rounded net.
	FWindwardLedgerLine MonthLines[] = {
		{ TEXT("Tax"), LOCTEXT("LedgerTax", "Tax from workers"), Tax, false },
		{ TEXT("Sales"), LOCTEXT("LedgerSales", "Electricity sales"), FMath::RoundToInt(MonthSales), false },
		{ TEXT("Business"), LOCTEXT("LedgerBusiness", "Business income"), FMath::RoundToInt(Business), false },
		{ TEXT("Market"), LOCTEXT("LedgerMarket", "Market"), MarketIncome, false },
		{ TEXT("CoalFuel"), LOCTEXT("LedgerCoalFuel", "Coal fuel"), -FMath::RoundToInt(CoalFuel), false },
		{ TEXT("Upkeep"), LOCTEXT("LedgerUpkeep", "Upkeep"), -FMath::RoundToInt(Upkeep), false },
		{ TEXT("LoanPayment"), LOCTEXT("LedgerLoanPayment", "Loan payment"), -LoanPaid, false },
		{ TEXT("Dividend"), LOCTEXT("LedgerDividend", "Dividends on community shares"), -FMath::RoundToInt(Dividend), false },
		{ TEXT("Retraining"), LOCTEXT("LedgerRetraining", "Retraining centre"), -RetrainingCost, false },
	};
	int32 LineSum = 0;
	FWindwardLedgerLine* Largest = &MonthLines[0];
	for (FWindwardLedgerLine& Line : MonthLines)
	{
		LineSum += Line.Amount;
		if (FMath::Abs(Line.Amount) > FMath::Abs(Largest->Amount))
		{
			Largest = &Line;
		}
	}
	Largest->Amount += Metrics.LastMonthNet - LineSum;
	for (const FWindwardLedgerLine& Line : MonthLines)
	{
		AddLedger(Line.Key, Line.Label, Line.Amount, Line.bOneOff);
	}

	CheckGrantPromise();

	// Close this month's ledger and start the next one.
	CurrentLedger.Net = Metrics.LastMonthNet;
	const int32 NextLedgerMonth = CurrentLedger.Month + 1;
	LedgerHistory.Add(MoveTemp(CurrentLedger));
	while (LedgerHistory.Num() > FMath::Max(1, LedgerMonthsKept))
	{
		LedgerHistory.RemoveAt(0);
	}
	CurrentLedger = FWindwardLedger();
	CurrentLedger.Month = NextLedgerMonth;
	UpdateBankruptcy();

	// ----- Carbon budget -----
	CO2Committed += MonthCoalCO2;

	// After the happiness above was counted: high bills lower it from the next month on.
	CloseEnergyBills();
	StepDistricts();
	StepOpposition();
	StepGreenTide();
	UpdatePromises(false);

	// ----- Month report and goal scores -----
	FWindwardMonthReport& Report = ReportHistory.AddDefaulted_GetRef();
	Report.Month = static_cast<int32>(EndedMonthHour / HoursPerMonth()) + 1;
	Report.Wind = TodayWind;
	Report.Money = Metrics.Money;
	Report.Net = Metrics.LastMonthNet;
	Report.CleanPercent = LastMonthCleanPercent;
	Report.CO2TotalTonnes = CO2Committed;
	Report.DemandMWh = MonthDemandKWh / 1000.0f;
	Report.CoalMWh = MonthCoalKWh / 1000.0f;
	Report.CleanMWh = MonthCleanKWh / 1000.0f;
	Report.SoldMWh = MonthSoldKWh / 1000.0f;
	Report.Happiness = Metrics.Happiness;
	Report.Workers = Metrics.Workers;
	Report.Employed = Metrics.Employed;
	Report.Jobs = Metrics.Jobs;
	Report.Retrained = Retrained;
	Report.People = Metrics.Population;
	Report.BlackoutHours = MonthBlackoutHours;
	Report.Hours = HoursInEndedMonth;
	Report.LoanOwed = static_cast<float>(LoanOwed);
	Report.EnergyPoorPercent = Metrics.EnergyPoorPercent;
	Report.AverageBillPercent = Metrics.AverageBillPercent;
	Report.Support = GetAverageSupport();
	Report.Awareness = GetAverageAwareness();
	Report.SupportChange = Report.Support - (ReportHistory.Num() > 1 ? ReportHistory[ReportHistory.Num() - 2].Support : StartAverageSupport);
	StepScores();

	// ----- Market -----
	const EWindwardMarketState NewMarket = Metrics.Happiness < MarketPartlyOpenAt ? EWindwardMarketState::Empty
		: Metrics.Happiness < MarketBusyAt ? EWindwardMarketState::PartlyOpen : EWindwardMarketState::Busy;
	if (NewMarket == EWindwardMarketState::Busy)
	{
		Say(TEXT("Shop owner"), TEXT("The stalls are full again. People have work, and a reason to come out."), TEXT("MarketBusy"));
	}
	Metrics.Market = NewMarket;

	// ----- People move: unhappy families leave, a happy town fills empty homes -----
	{
		int32 Left = 0, Arrived = 0;
		for (FWindwardBuilding& B : Buildings)
		{
			if (!B.Data || B.Data->Role != EWindwardRole::Home || !B.IsBuilt())
			{
				continue;
			}
			if (B.bLivedIn && B.Happiness < MoveOutBelowHappiness && NextRandom() < MoveOutChance)
			{
				B.bLivedIn = false;
				// The next family starts without a bill.
				B.LastBill = 0.0f;
				B.LastBillPercent = -1.0f;
				B.bEnergyPoor = false;
				UpdateVisual(B);
				++Left;
			}
			else if (!B.bLivedIn && B.bPlayerBuilt == false && Metrics.Happiness >= MoveInAboveHappiness && NextRandom() < MoveInChance)
			{
				B.bLivedIn = true;
				UpdateVisual(B);
				++Arrived;
			}
		}
		if (Left > 0)
		{
			Say(TEXT("Neighbour"), TEXT("Another family packed up and left. Too much smoke, too few jobs."), NAME_None);
		}
		if (Arrived > 0)
		{
			Say(TEXT("Mayor"), TEXT("New families are moving into the empty houses. Word is getting around."), TEXT("FirstMoveIn"));
		}
		if (Left > 0 || Arrived > 0)
		{
			bNetworkDirty = true;
			bEnvironmentDirty = true;
		}
	}

	GrowZones();
	StepRetraining();

	// ----- Reset the month -----
	MonthDemandKWh = MonthUsedKWh = MonthCleanKWh = MonthCoalKWh = MonthCoalCO2 = MonthSoldKWh = MonthSales = 0.0f;
	MonthBlackoutHours = 0;
	bMonthPromiseBlackout = false;
	for (FWindwardBuilding& B : Buildings)
	{
		B.BlackoutHoursThisMonth = 0;
		B.PoweredHoursThisMonth = 0;
		B.MonthEnergyKWh = B.MonthStartEnergyKWh = 0.0f;
	}
	RecalculateEnvironment();

	// Field note once coal smoke has cleared from homes.
	const FWindwardBuilding* Coal = Buildings.FindByPredicate([](const FWindwardBuilding& B) { return B.Data->Role == EWindwardRole::CoalPlant; });
	if (Coal && !Coal->IsCoalRunning())
	{
		float Sum = 0.0f;
		int32 Count = 0;
		for (const FWindwardBuilding& B : Buildings)
		{
			if (B.Data->Role == EWindwardRole::Home && B.bLivedIn)
			{
				Sum += PollutionLayer.Get(B.Origin);
				++Count;
			}
		}
		if (Count > 0 && Sum / Count < 5.0f)
		{
			Say(TEXT("Field note"), TEXT("Coal smoke was the main cause of the town's bad air. With it gone, homes are healthier and happier."), TEXT("ClearAir"));
		}
	}

	RefreshMetrics();
	Report.Approval = GetApproval();
	Report.Opposition = Opposition;
	Report.GreenTide = GreenTide;
	{
		const FWindwardScores Now = GetScores();
		UE_LOG(LogTemp, Display, TEXT("Windward %02d/%d | Quotient %.1f | Clean %.0f%% [%.0f] | Jobs %.0f%% [%.0f] | Happiness %.0f [%.0f] | CO2 %.0f of %.0f t [%.0f] | Money %d (%+d) | People %d | Buildings %d | Blackout months %d | Smoke drift %.0f deg push %.2f"),
			Metrics.Month, Metrics.Year, Now.Quotient, LastMonthCleanPercent, Now.GetGoal(7), Metrics.JobsPercent, Now.GetGoal(9), Metrics.Happiness, Now.GetGoal(11),
			Metrics.CO2UsedTonnes, Metrics.CarbonBudgetTonnes, Now.GetGoal(13), Metrics.Money, Metrics.LastMonthNet, Metrics.Population, Buildings.Num(), Metrics.BlackoutMonthsInLastYear, Metrics.SmokeDriftDegrees, Metrics.SmokePush);
	}
	// Here too, so the last month can still reach a milestone.
	CheckMilestones();
	OnMonthPassed.Broadcast(Metrics);
	CheckGameEnd();
	if (!bGameOver)
	{
		if (YearCardMonths.Contains(Report.Month))
		{
			UE_LOG(LogTemp, Display, TEXT("Windward year card, month %d"), Report.Month);
			bYearCardOpen = !bAnswerEvents;
		}
		StepEvents();
	}
}

void AWindwardSimulation::CloseEnergyBills()
{
	int32 Households = 0, Poor = 0;
	float PercentSum = 0.0f;
	for (FWindwardBuilding& B : Buildings)
	{
		if (B.Data->Role == EWindwardRole::Home && B.bLivedIn && B.IsBuilt())
		{
			const int32 Count = GetHouseholds(B);
			B.LastBill = B.MonthBill / Count;
			B.LastBillPercent = B.LastBill / FMath::Max(HouseholdIncome, 0.01f) * 100.0f;
			B.bEnergyPoor = B.LastBillPercent > EnergyPoorAbovePercent;
			Households += Count;
			Poor += B.bEnergyPoor ? Count : 0;
			PercentSum += B.LastBillPercent * Count;
		}
		B.MonthBill = 0.0f;
	}
	Metrics.EnergyPoorPercent = Households > 0 ? 100.0f * Poor / Households : 0.0f;
	Metrics.AverageBillPercent = Households > 0 ? PercentSum / Households : 0.0f;
	GiveNotes(EWindwardNoteTrigger::EnergyPoor, Metrics.EnergyPoorPercent);
	BillMonths.Add(Households > 0 ? Metrics.AverageBillPercent : -1.0f);
	if (BillMonths.Num() > 12)
	{
		BillMonths.RemoveAt(0);
	}
}

void AWindwardSimulation::RebuildNetworks()
{
	// Only cells that conduct (buildings, power lines, and roads if they carry power) are visited,
	// so the cost grows with the town, not the map.
	NetworkOf.Reset(INDEX_NONE);
	NetworkHasSource.Reset();

	TArray<FIntPoint> Seeds;
	Seeds.Reserve(CellBuilding.Cells.Num() + LineLayer.Cells.Num());
	for (const TPair<FIntPoint, int32>& P : CellBuilding.Cells) { Seeds.Add(P.Key); }
	for (const TPair<FIntPoint, uint8>& P : LineLayer.Cells) { Seeds.Add(P.Key); }
	if (bRoadsCarryPower)
	{
		for (const TPair<FIntPoint, uint8>& P : RoadLayer.Cells) { Seeds.Add(P.Key); }
	}

	int32 NextNet = 0;
	TArray<FIntPoint> Stack;
	for (const FIntPoint& Seed0 : Seeds)
	{
		if (NetworkOf.Get(Seed0) != INDEX_NONE || !IsConductor(Seed0))
		{
			continue;
		}
		NetworkOf.Set(Seed0, NextNet);
		Stack.Reset();
		Stack.Add(Seed0);
		while (Stack.Num() > 0)
		{
			const FIntPoint C = Stack.Pop(EAllowShrinking::No);
			for (const FIntPoint& D : GDirs)
			{
				const FIntPoint NC = C + D;
				if (InBounds(NC) && NetworkOf.Get(NC) == INDEX_NONE && IsConductor(NC))
				{
					NetworkOf.Set(NC, NextNet);
					Stack.Add(NC);
				}
			}
		}
		NetworkHasSource.Add(false);
		++NextNet;
	}

	TArray<int32> RoadCells;
	RoadCells.SetNumZeroed(NextNet);
	const bool bFloodNow = FindActiveEvent(EWindwardEventType::Flood) != nullptr;
	for (const TPair<FIntPoint, uint8>& P : RoadLayer.Cells)
	{
		const int32 Net = NetworkOf.Get(P.Key);
		// Streetlights under water are off.
		if (Net != INDEX_NONE && !(bFloodNow && IsInRiverside(P.Key)))
		{
			++RoadCells[Net];
		}
	}
	NetworkStreetlights.Reset();
	for (const int32 Count : RoadCells)
	{
		NetworkStreetlights.Add(Count / FMath::Max(1, RoadCellsPerStreetlight));
	}

	// Distance (in cells along the network) from the nearest power source, used to decide who goes dark first.
	TMap<FIntPoint, int32> Dist;
	TArray<FIntPoint> Queue;
	for (FWindwardBuilding& B : Buildings)
	{
		B.NetworkId = NetworkOf.Get(B.Origin);
		if (B.NetworkId != INDEX_NONE && IsSource(B))
		{
			NetworkHasSource[B.NetworkId] = true;
			for (int32 Y = B.Origin.Y; Y < B.Origin.Y + B.Size.Y; ++Y)
			{
				for (int32 X = B.Origin.X; X < B.Origin.X + B.Size.X; ++X)
				{
					const FIntPoint C(X, Y);
					if (!Dist.Contains(C))
					{
						Dist.Add(C, 0);
						Queue.Add(C);
					}
				}
			}
		}
	}
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const FIntPoint C = Queue[Head];
		const int32 Here = Dist.FindRef(C);
		for (const FIntPoint& D : GDirs)
		{
			const FIntPoint NC = C + D;
			if (InBounds(NC) && !Dist.Contains(NC) && IsConductor(NC))
			{
				Dist.Add(NC, Here + 1);
				Queue.Add(NC);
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
				if (const int32* Found = Dist.Find(FIntPoint(X, Y)))
				{
					Best = FMath::Min(Best, *Found);
				}
			}
		}
		B.DistanceToSource = Best;
	}
	bNetworkDirty = false;
	bPowerMarksDirty = true;
}

void AWindwardSimulation::RecalculateEnvironment()
{
	if (bNetworkDirty)
	{
		RebuildNetworks();
	}

	// Sparse: only cells inside some building's ring are touched.
	TMap<FIntPoint, float> Cleaning;
	PollutionLayer.Reset(0.0f);
	NoiseLayer.Reset(0);
	ParkRing.Reset(0);
	MarketRing.Reset(0);

	for (const FWindwardBuilding& B : Buildings)
	{
		const UWindwardBuildingData* D = B.Data;
		if (!B.IsBuilt())
		{
			continue;
		}
		const bool bActive = D->Role != EWindwardRole::CoalPlant || B.IsCoalRunning();
		const float Pollution = PollutionNow(B);
		if (Pollution > 0.0f)
		{
			// Smoke drifts with the wind: it reaches further downwind and less far upwind (an egg-shaped plume).
			ForEachPlumeCell(B.Origin, B.Size, Pollution, D->PollutionRadius,
				[&](const FIntPoint& C, float Amount) { PollutionLayer.Cells.FindOrAdd(C) += Amount; });
		}
		if (bActive && B.NoisePenalty > 0)
		{
			ForEachInRing(B, D->NoiseRadius, [&](const FIntPoint& I, float) { NoiseLayer.Set(I, FMath::Max(NoiseLayer.Get(I), B.NoisePenalty)); });
		}
		if (D->PollutionCleaning > 0.0f)
		{
			ForEachInRing(B, D->PollutionCleaningRadius, [&](const FIntPoint& I, float) { Cleaning.FindOrAdd(I) += D->PollutionCleaning; });
		}
		if (D->HappinessBonus > 0)
		{
			if (D->Role == EWindwardRole::Market && Metrics.Market != EWindwardMarketState::Empty)
			{
				ForEachInRing(B, D->HappinessRadius, [&](const FIntPoint& I, float) { MarketRing.Set(I, FMath::Max<uint8>(MarketRing.Get(I), static_cast<uint8>(FMath::Clamp(D->HappinessBonus, 0, 255)))); });
			}
			else if (D->Role != EWindwardRole::Market)
			{
				ForEachInRing(B, D->HappinessRadius, [&](const FIntPoint& I, float) { ParkRing.Set(I, FMath::Max<uint8>(ParkRing.Get(I), static_cast<uint8>(FMath::Clamp(D->HappinessBonus, 0, 255)))); });
			}
		}
	}
	for (TPair<FIntPoint, float>& P : PollutionLayer.Cells)
	{
		P.Value = FMath::Clamp(P.Value - FMath::Min(MaxPollutionCleaningPerCell, Cleaning.FindRef(P.Key)), 0.0f, 100.0f);
	}

	float HappySum = 0.0f;
	int32 Homes = 0, Population = 0;
	FWindwardJobs Jobs;
	/** Everyone the coal plant employs at full strength, also after it closed. */
	int32 CoalPlantStaff = 0;
	float CleanJobsMW = 0.0f;
	HomesInMarketRing = 0;
	for (FWindwardDistrict& District : DistrictStates)
	{
		District.People = District.Homes = 0;
	}
	// Town-wide links between the goals (read from last month so they don't feed back within a month).
	const int32 UnemploymentHit = -FMath::RoundToInt(FMath::Max(0.0f, JobsTarget - Metrics.JobsPercent) * UnemploymentHappinessFactor);
	const int32 CleanPride = FMath::RoundToInt(CleanEnergyPrideBonus * FMath::Clamp(LastMonthCleanPercent / 100.0f, 0.0f, 1.0f));
	const bool bClimateWorry = Metrics.CarbonBudgetTonnes > 0.0f && Metrics.CO2UsedTonnes / Metrics.CarbonBudgetTonnes >= ClimateWorryAtBudgetShare;

	for (FWindwardBuilding& B : Buildings)
	{
		const UWindwardBuildingData* D = B.Data;
		CoalPlantStaff += D->Role == EWindwardRole::CoalPlant ? D->Jobs : 0;
		if (!B.IsBuilt())
		{
			B.HappinessFactors.Reset();
			// Nobody builds yet during a consultation or a protest, or while residents are still raising money.
			Jobs.Construction += B.IsWaitingToStart() ? 0 : ConstructionJobsPerProject;
			continue;
		}
		CleanJobsMW += CleanJobsBuildings.Contains(D->GetFName()) ? B.MaxOutputKW / 1000.0f : 0.0f;
		if (D->Role == EWindwardRole::Home)
		{
			B.HappinessFactors.Reset();
			if (!B.bLivedIn)
			{
				B.Happiness = 0.0f;
				continue;
			}
			const FIntPoint I = B.Origin + FIntPoint(B.Size.X / 2, B.Size.Y / 2);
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
			Add(LOCTEXT("HPark", "Park nearby"), ParkRing.Get(I));
			Add(LOCTEXT("HMarket", "Market nearby"), MarketRing.Get(I));
			Add(LOCTEXT("HPoll", "Pollution"), -FMath::RoundToInt(PollutionLayer.Get(I) * PollutionHappinessFactor));
			Add(LOCTEXT("HNoise", "Noise"), -NoiseLayer.Get(I));
			Add(LOCTEXT("HNoPower", "No power this month"), B.BlackoutHoursThisMonth > 0 ? -BlackoutPenalty : 0);
			Add(LOCTEXT("HBills", "High energy bills"), B.bEnergyPoor ? -HighBillPenalty : 0);
			Add(LOCTEXT("HJobs", "Too few jobs in town"), UnemploymentHit);
			Add(LOCTEXT("HClean", "Proud of clean power"), CleanPride);
			Add(LOCTEXT("HClimate", "Worried: carbon budget running out"), bClimateWorry ? -ClimateWorryPenalty : 0);

			int32 Total = 0;
			for (const FWindwardHappinessFactor& F : B.HappinessFactors)
			{
				Total += F.Amount;
			}
			B.Happiness = FMath::Clamp(static_cast<float>(Total), 0.0f, 100.0f);
			HappySum += B.Happiness;
			++Homes;
			Population += D->Residents;
			if (const int32 District = GetDistrictAt(B.Origin); DistrictStates.IsValidIndex(District))
			{
				DistrictStates[District].People += D->Residents;
				++DistrictStates[District].Homes;
			}
			HomesInMarketRing += MarketRing.Get(I) > 0 ? 1 : 0;
		}
		else if (D->Role == EWindwardRole::Industry)
		{
			Jobs.Industry += D->Jobs;
		}
		else if (D->Role == EWindwardRole::CoalPlant)
		{
			Jobs.Fossil += CoalJobsNow(B);
			Jobs.CleanOperations += B.CoalStage == EWindwardCoalStage::Repurposed ? RepurposeJobs : 0;
		}
		else if (D->Role == EWindwardRole::Service)
		{
			Jobs.Services += TownServiceJobs;
		}
		else if (D->Role == EWindwardRole::Market)
		{
			Jobs.Services += Metrics.Market == EWindwardMarketState::Busy ? D->Jobs : Metrics.Market == EWindwardMarketState::PartlyOpen ? D->Jobs / 3 : 0;
		}
	}

	Metrics.Happiness = Homes > 0 ? HappySum / Homes : static_cast<float>(BaseHappiness);
	Metrics.Population = Population;
	Metrics.Workers = Population / 2;
	Jobs.CleanOperations += FMath::RoundToInt(CleanJobsMW * CleanJobsPerMW);
	Metrics.Jobs = Jobs;
	Metrics.JobsAvailable = Jobs.Total();
	// Coal workers only take other work once they are retrained.
	const int32 CoalWorkers = FMath::Min(CoalPlantStaff, Metrics.Workers);
	const int32 AtPlant = FMath::Min(Jobs.Fossil, CoalWorkers);
	Metrics.Employed = AtPlant + FMath::Min(Jobs.Other(), Metrics.Workers - CoalWorkers + FMath::Min(Retrained, CoalWorkers - AtPlant));
	Metrics.JobsPercent = Metrics.Workers > 0 ? 100.0f * Metrics.Employed / Metrics.Workers : 100.0f;
	bEnvironmentDirty = false;
}

bool AWindwardSimulation::NeedsJobsAfterCoal() const
{
	// Jobs on offer, not people in work: more industry does not help a coal worker who still needs retraining.
	return Buildings.ContainsByPredicate([](const FWindwardBuilding& B) { return B.Data && B.Data->Role == EWindwardRole::CoalPlant && B.CoalStage >= EWindwardCoalStage::Announced; })
		&& 100.0f * Metrics.Jobs.Other() < IndustryGrowsBelowJobsPercent * Metrics.Workers;
}

void AWindwardSimulation::GrowZones()
{
	const float H = Metrics.Happiness;
	const int32 Target = FMath::FloorToInt(GrowthPerMonthAtHappiness50 * H / 50.0f);
	const bool bWantHomes = Metrics.JobsPercent >= IndustryGrowsBelowJobsPercent || H >= FlatBlocksFromHappiness;
	const bool bWantIndustry = Metrics.JobsPercent < IndustryGrowsBelowJobsPercent || NeedsJobsAfterCoal();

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
		// A lot's top-left cell must be zoned, so only zoned cells are checked (cost grows with zones, not the map).
		// With the road-driven grid, lots may be rotated and the front edge must face the road.
		TArray<TPair<FIntPoint, bool>> Lots;
		const bool bSquare = Data->Footprint.X == Data->Footprint.Y;
		for (const TPair<FIntPoint, uint8>& P : ZoneLayer.Cells)
		{
			const FIntPoint& O = P.Key;
			if (P.Value != static_cast<uint8>(Zone))
			{
				continue;
			}
			for (const bool bRot : { false, true })
			{
				if (bRot && (bSquare || !bRoadDrivenGrid))
				{
					continue;
				}
				const FIntPoint Size = bRot ? FIntPoint(Data->Footprint.Y, Data->Footprint.X) : Data->Footprint;
				const bool bRoadOk = bRoadDrivenGrid ? FrontTouchesRoad(O, Size, bRot) : TouchesRoad(O, Size);
				if (bRoadOk && LotIsFree(O, Size, Zone) && TouchesPoweredCell(O, Size))
				{
					Lots.Add(TPair<FIntPoint, bool>(O, bRot));
				}
			}
		}
		Lots.Sort([](const TPair<FIntPoint, bool>& A, const TPair<FIntPoint, bool>& B)
		{
			return A.Key.Y != B.Key.Y ? A.Key.Y < B.Key.Y : A.Key.X != B.Key.X ? A.Key.X < B.Key.X : (!A.Value && B.Value);
		});
		if (Lots.Num() == 0)
		{
			continue;
		}
		const TPair<FIntPoint, bool> Pick = Lots[FMath::Min(Lots.Num() - 1, static_cast<int32>(NextRandom() * Lots.Num()))];
		if (PlaceBuilding(Data, Pick.Key, Pick.Value, false, true) != INDEX_NONE)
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
	Metrics.CO2RateTonnesPerYear = LastMonthCO2Rate;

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

void AWindwardSimulation::StepScores()
{
	const FWindwardMonthReport& Now = ReportHistory.Last();

	// ----- Averages over the last months -----
	const int32 Months = FMath::Min(FMath::Max(1, ScoreMonths), ReportHistory.Num());
	float LitHours = 0.0f, Support = 0.0f, Awareness = 0.0f;
	for (int32 i = ReportHistory.Num() - Months; i < ReportHistory.Num(); ++i)
	{
		const FWindwardMonthReport& R = ReportHistory[i];
		LitHours += 100.0f * (1.0f - static_cast<float>(R.BlackoutHours) / FMath::Max(1, R.Hours)) / Months;
		Support += R.Support / Months;
		Awareness += R.Awareness / Months;
	}
	const float Clean = AverageCleanPercent(ScoreMonths);

	// ----- Homes, counted per household. One without power all month only counts in the total -----
	int32 Homes = 0, Powered = 0, NotPoor = 0;
	float Energy = 0.0f, StartEnergy = 0.0f, Air = 0.0f;
	for (const FWindwardBuilding& B : Buildings)
	{
		// A home finished in the month's last hour was not there during the month.
		if (B.Data->Role != EWindwardRole::Home || !B.bLivedIn || !B.IsBuilt() || B.FinishedAtHour >= TotalHours)
		{
			continue;
		}
		const int32 Count = GetHouseholds(B);
		Homes += Count;
		Air += Count * (100.0f - PollutionLayer.Get(B.Origin + FIntPoint(B.Size.X / 2, B.Size.Y / 2)));
		if (B.PoweredHoursThisMonth > 0)
		{
			Powered += Count;
			NotPoor += B.bEnergyPoor ? 0 : Count;
			Energy += B.MonthEnergyKWh;
			StartEnergy += B.MonthStartEnergyKWh;
		}
	}
	// A town without homes scores 0 on all of these.
	const float PerHome = Homes > 0 ? 1.0f / Homes : 0.0f;
	const float NotPoorPercent = 100.0f * NotPoor * PerHome;
	const float Cut = StartEnergy > 0.0f ? 1.0f - Energy / StartEnergy : 0.0f;
	const float EnergyScore = 100.0f * FMath::Clamp(Cut / FMath::Max(EnergyCutForFullScore, 0.01f), 0.0f, 1.0f) * Powered * PerHome;

	// ----- Coal: the plant that is furthest behind. A town without one has nothing to clean up -----
	float Industry = 100.0f;
	FString IndustryDetail = TEXT("No coal plant");
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.Data->Role == EWindwardRole::CoalPlant)
		{
			const float Score = B.bForcedClosed ? ForcedCloseScore : CoalStageScores.FindRef(B.CoalStage);
			if (Score <= Industry)
			{
				Industry = Score;
				IndustryDetail = B.bForcedClosed ? FString(TEXT("Coal closed by force"))
					: FString::Printf(TEXT("Coal: %s"), *StaticEnum<EWindwardCoalStage>()->GetDisplayNameTextByValue(static_cast<int64>(B.CoalStage)).ToString().ToLower());
			}
		}
	}

	// ----- Carbon -----
	const float Budget = Metrics.CarbonBudgetTonnes;
	const float TimeLeft = 1.0f - FMath::Min(1.0f, static_cast<float>(Now.Month) / GetTermMonths());
	const float Allowed = Budget * (1.0f - TimeLeft * TimeLeft);
	// A town that starts without coal has no budget.
	const float Carbon = bClimateEmergency ? 0.0f : Budget <= 0.0f ? 100.0f
		: 100.0f * (1.0f - FMath::Clamp((Now.CO2TotalTonnes - Allowed) / (Budget * FMath::Max(CarbonOverForZero, 0.01f)), 0.0f, 1.0f));
	const bool bFloodCounts = Now.Month >= FloodScoreFromMonth;

	// ----- Put together. To add a part, add a row; its weight is shared out over the goal -----
	const int32 JobsNeeded = FMath::Max3(1, Now.Workers, StartWorkers);
	FWindwardScores& Scores = ScoreHistory.AddDefaulted_GetRef();
	Scores.Month = Now.Month;
	Scores.Events = ActiveEvents;
	Scores.Goals = {
		{ 7, 0.0f, Goal7Weight, {
			{ TEXT("CleanPower"), LOCTEXT("ScoreClean", "Clean power"), FString::Printf(TEXT("%.0f%% on average"), Clean), Clean, ScoreCleanPowerWeight },
			{ TEXT("NoBlackout"), LOCTEXT("ScoreLit", "Hours without a blackout"), FString::Printf(TEXT("%.0f%% on average"), LitHours), LitHours, ScoreNoBlackoutWeight },
			{ TEXT("EnergyUse"), LOCTEXT("ScoreEnergy", "Energy per household"), Powered == 0 ? FString(TEXT("No homes with power"))
				: FString::Printf(TEXT("%.0f%% %s than at the start"), FMath::Abs(Cut) * 100.0f, Cut >= 0.0f ? TEXT("less") : TEXT("more")), EnergyScore, ScoreEnergyUseWeight },
			{ TEXT("FairBills"), LOCTEXT("ScoreBills", "Affordable bills"), FString::Printf(TEXT("%.0f%% of homes"), NotPoorPercent), NotPoorPercent, ScoreFairBillsWeight } } },
		{ 9, 0.0f, Goal9Weight, {
			{ TEXT("Jobs"), LOCTEXT("ScoreJobs", "Jobs filled"), FString::Printf(TEXT("%d of %d"), Now.Employed, JobsNeeded), FMath::Min(100.0f, 100.0f * Now.Employed / JobsNeeded), ScoreJobsWeight },
			{ TEXT("CleanIndustry"), LOCTEXT("ScoreIndustry", "Clean industry"), IndustryDetail, Industry, ScoreCleanIndustryWeight } } },
		{ 11, 0.0f, Goal11Weight, {
			{ TEXT("CleanAir"), LOCTEXT("ScoreAir", "Clean air over homes"), Homes > 0 ? FString::Printf(TEXT("Pollution %.0f"), 100.0f - Air * PerHome) : FString(TEXT("No homes")), Air * PerHome, ScoreCleanAirWeight },
			{ TEXT("NotEnergyPoor"), LOCTEXT("ScorePoor", "Not energy poor"), FString::Printf(TEXT("%.0f%% of homes"), NotPoorPercent), NotPoorPercent, ScoreNotEnergyPoorWeight },
			{ TEXT("Support"), LOCTEXT("ScoreSupport", "Support"), FString::Printf(TEXT("%.0f on average"), Support), Support, ScoreSupportWeight } } },
		{ 13, 0.0f, Goal13Weight, {
			{ TEXT("Carbon"), LOCTEXT("ScoreCarbon", "Carbon on track"), bClimateEmergency ? FString(TEXT("Climate emergency"))
				: FString::Printf(TEXT("%.0f t, %.0f allowed"), Now.CO2TotalTonnes, Allowed), Carbon, ScoreCarbonWeight },
			{ TEXT("Flood"), LOCTEXT("ScoreFlood", "Flood protection"), !bFloodCounts ? FString::Printf(TEXT("Counts from month %d"), FloodScoreFromMonth)
				: FString(AreDefencesFinished() ? TEXT("Defences finished") : TEXT("No finished defences")), AreDefencesFinished() ? 100.0f : 0.0f, bFloodCounts ? ScoreFloodWeight : 0.0f },
			{ TEXT("Awareness"), LOCTEXT("ScoreAwareness", "Awareness"), FString::Printf(TEXT("%.0f on average"), Awareness), Awareness, ScoreAwarenessWeight } } },
	};
	float QuotientSum = 0.0f, GoalWeights = 0.0f;
	FString Log;
	for (FWindwardGoalScore& G : Scores.Goals)
	{
		float PartWeights = 0.0f;
		for (const FWindwardScorePart& P : G.Parts)
		{
			PartWeights += P.Weight;
		}
		FString Parts;
		for (FWindwardScorePart& P : G.Parts)
		{
			P.Weight = PartWeights > 0.0f ? 100.0f * P.Weight / PartWeights : 0.0f;
			G.Score += P.Score * P.Weight / 100.0f;
			Parts += FString::Printf(TEXT(" %s %.1f x%.0f%%"), *P.Key.ToString(), P.Score, P.Weight);
		}
		QuotientSum += G.Score * G.Weight;
		GoalWeights += G.Weight;
		Log += FString::Printf(TEXT(" | SDG%d %.1f:%s"), G.Goal, G.Score, *Parts);
	}
	Scores.Quotient = GoalWeights > 0.0f ? FMath::RoundToFloat(QuotientSum / GoalWeights * 10.0f) / 10.0f : 0.0f;
	UE_LOG(LogTemp, Display, TEXT("Windward scores, month %d | Quotient %.1f%s"), Scores.Month, Scores.Quotient, *Log);
}

namespace
{
	/** True if this event can lower this part of a score. */
	bool CanEventLower(EWindwardEventType Type, FName Part)
	{
		const bool bHomes = Part == TEXT("FairBills") || Part == TEXT("NotEnergyPoor");
		const bool bBlackout = Part == TEXT("NoBlackout");
		switch (Type)
		{
		case EWindwardEventType::BoilerFailure: return bBlackout || bHomes;
		case EWindwardEventType::CalmSpell: return bBlackout || bHomes || Part == TEXT("CleanPower");
		case EWindwardEventType::Flood: return bBlackout || bHomes || Part == TEXT("Support") || Part == TEXT("CleanPower");
		case EWindwardEventType::Heatwave: return bBlackout || bHomes || Part == TEXT("EnergyUse");
		case EWindwardEventType::Scandal: return Part == TEXT("Support");
		default: return false;
		}
	}
}

TArray<FWindwardQuotientMove> AWindwardSimulation::FindQuotientMoves(int32 Count) const
{
	TArray<FWindwardQuotientMove> Moves;
	const bool bCoalForced = Buildings.ContainsByPredicate([](const FWindwardBuilding& B) { return B.bForcedClosed; });
	for (int32 i = 1; i < ScoreHistory.Num(); ++i)
	{
		const FWindwardScores& Old = ScoreHistory[i - 1];
		const FWindwardScores& New = ScoreHistory[i];
		const float Change = New.Quotient - Old.Quotient;
		if (FMath::IsNearlyZero(Change, 0.05f))
		{
			continue;
		}
		// The part that pushed the Quotient furthest in the direction it went.
		const FWindwardScorePart* Best = nullptr;
		const FWindwardScorePart* BestOld = nullptr;
		float BestPush = 0.0f;
		for (int32 g = 0; g < New.Goals.Num(); ++g)
		{
			const FWindwardGoalScore& Goal = New.Goals[g];
			float Unexplained = Goal.Score - Old.Goals[g].Score;
			int32 Joined = INDEX_NONE;
			TArray<float> Pushes;
			for (int32 p = 0; p < Goal.Parts.Num(); ++p)
			{
				const FWindwardScorePart& Before = Old.Goals[g].Parts[p];
				Pushes.Add((Goal.Parts[p].Score - Before.Score) * Before.Weight / 100.0f);
				Unexplained -= Pushes.Last();
				Joined = Before.Weight <= 0.0f && Goal.Parts[p].Weight > 0.0f ? p : Joined;
			}
			if (Joined != INDEX_NONE)
			{
				// A part that starts to count takes weight from the others. That is its doing.
				Pushes[Joined] += Unexplained;
			}
			for (int32 p = 0; p < Pushes.Num(); ++p)
			{
				const float Push = Pushes[p] * Goal.Weight * FMath::Sign(Change);
				if (Push > BestPush)
				{
					BestPush = Push;
					Best = &Goal.Parts[p];
					BestOld = &Old.Goals[g].Parts[p];
				}
			}
		}
		if (!Best)
		{
			continue;
		}
		FText Cause = BestOld->Weight <= 0.0f ? FText::Format(LOCTEXT("MoveJoined", "{0} starts to count, at {1}"), Best->Label, FMath::RoundToInt(Best->Score))
			: FText::Format(LOCTEXT("MovePart", "{0}, {1} to {2}"), Best->Label, FMath::RoundToInt(BestOld->Score), FMath::RoundToInt(Best->Score));
		if (Best->Key == TEXT("CleanIndustry"))
		{
			Cause = FText::Format(LOCTEXT("MoveCoal", "{0} ({1})"), Cause, FText::FromString(Best->Detail));
		}
		// The emergency can come late in a month, so the month after it is its work too.
		const bool bEmergency = EmergencyMonth > 0 && (New.Month == EmergencyMonth || New.Month == EmergencyMonth + 1) && (bCoalForced || Best->Key == TEXT("Carbon"));
		const FWindwardActiveEvent* Event = New.Events.FindByPredicate([Best](const FWindwardActiveEvent& E) { return CanEventLower(E.Type, Best->Key); });
		if (Change < 0.0f && (bEmergency || Event))
		{
			Cause = FText::Format(LOCTEXT("MoveEvent", "{0}: {1}"), bEmergency ? LOCTEXT("MoveEmergency", "Climate emergency") : Event->Title, Cause);
		}
		Moves.Add({ New.Month, Change, Cause });
	}
	Moves.StableSort([](const FWindwardQuotientMove& A, const FWindwardQuotientMove& B) { return FMath::Abs(A.Change) > FMath::Abs(B.Change); });
	Moves.SetNum(FMath::Clamp(Count, 0, Moves.Num()));
	Moves.Sort([](const FWindwardQuotientMove& A, const FWindwardQuotientMove& B) { return A.Month < B.Month; });
	return Moves;
}

EWindwardMedal AWindwardSimulation::GetMedalFor(float Quotient) const
{
	return Quotient >= PlatinumFrom ? EWindwardMedal::Platinum : Quotient >= GoldFrom ? EWindwardMedal::Gold
		: Quotient >= SilverFrom ? EWindwardMedal::Silver : Quotient >= BronzeFrom ? EWindwardMedal::Bronze : EWindwardMedal::None;
}

float AWindwardSimulation::AverageCleanPercent(int32 MaxMonths) const
{
	float Clean = 0.0f, Used = 0.0f;
	for (int32 i = FMath::Max(0, CleanMonths.Num() - MaxMonths); i < CleanMonths.Num(); ++i)
	{
		Clean += CleanMonths[i].CleanKWh;
		Used += CleanMonths[i].UsedKWh;
	}
	return Used > 0.0f ? Clean / Used * 100.0f : 0.0f;
}

float AWindwardSimulation::MilestoneCleanPercent() const
{
	return CleanMonths.Num() >= CleanMilestoneMonths ? AverageCleanPercent(CleanMilestoneMonths) : 0.0f;
}

void AWindwardSimulation::CheckCarbonBudget()
{
	// A town that starts without coal has no budget.
	if (bClimateEmergency || Metrics.CarbonBudgetTonnes <= 0.0f)
	{
		return;
	}
	GiveNotes(EWindwardNoteTrigger::CarbonBudget, 100.0f * Metrics.CO2UsedTonnes / Metrics.CarbonBudgetTonnes);
	if (Metrics.CO2UsedTonnes < Metrics.CarbonBudgetTonnes)
	{
		if (Metrics.CO2UsedTonnes >= Metrics.CarbonBudgetTonnes * CarbonWarningAtBudgetShare)
		{
			Say(TEXT("Climate warning"), *FString::Printf(TEXT("%.0f%% of the carbon budget is used. When it runs out, the coal plant closes for good."),
				CarbonWarningAtBudgetShare * 100.0f), TEXT("CarbonWarning"));
		}
		return;
	}

	bClimateEmergency = true;
	EmergencyMonth = CurrentLedger.Month;
	const bool bClosedNow = ForceCloseCoal();
	Say(TEXT("Climate emergency"), bClosedNow
		? TEXT("The carbon budget is used up. The coal plant has been closed for good.")
		: TEXT("The carbon budget is used up. The coal plant was already closed."), NAME_None);
}

void AWindwardSimulation::UpdateBankruptcy()
{
	MonthsPastDebtLimit = Metrics.Money < -DebtLimit ? MonthsPastDebtLimit + 1 : 0;
	const int32 MonthsLeft = BankruptAfterMonths - MonthsPastDebtLimit;
	if (MonthsLeft > 0 && BankruptcyWarningMonths.Contains(MonthsPastDebtLimit))
	{
		Say(TEXT("Debt warning"), *FString::Printf(TEXT("The town owes more than %d coins. If this lasts %d more month%s, an outside administrator takes over."),
			DebtLimit, MonthsLeft, MonthsLeft == 1 ? TEXT("") : TEXT("s")), NAME_None);
	}
}

void AWindwardSimulation::CheckGameEnd()
{
	if (bGameOver)
	{
		return;
	}

	if (MonthsPastDebtLimit >= BankruptAfterMonths)
	{
		Result.Reason = LOCTEXT("LoseMoney", "An outside administrator has taken over the town.");
	}
	else if (Metrics.MonthsElapsed >= GetTermMonths())
	{
		HoldElection();
	}
	else
	{
		return;
	}
	Result.FinalYearCleanPercent = AverageCleanPercent(12);
	Result.Medal = GetMedalFor(GetScores().Quotient);
	Result.Moves = FindQuotientMoves(QuotientMovesShown);
	Result.CO2UsedTonnes = GetLastMonthReport().CO2TotalTonnes;
	Result.CO2IfAllCoalTonnes = 0.0f;
	for (const FWindwardMonthReport& R : ReportHistory)
	{
		Result.CO2IfAllCoalTonnes += (R.CoalMWh + R.CleanMWh) * CoalReferenceCO2PerMWh;
	}
	Result.Outcomes.Reset();
	for (int32 i = 0; i < DistrictStates.Num(); ++i)
	{
		const FWindwardDistrict& D = DistrictStates[i];
		Result.Outcomes.Add({ Districts[i].Name, FMath::Clamp(Districts[i].StartSupport, 0.0f, 100.0f), D.Support, StartDistrictPeople[i], D.People, D.MonthConcern });
	}
	bGameOver = true;
	bPaused = true;
	UE_LOG(LogTemp, Display, TEXT("Windward game over after %d months | %s | Quotient %.1f, %s | final-year clean power %.1f%% | %s"), Metrics.MonthsElapsed,
		Result.bWon ? TEXT("won") : TEXT("not won"), GetScores().Quotient, *StaticEnum<EWindwardMedal>()->GetDisplayNameTextByValue(static_cast<int64>(Result.Medal)).ToString(), Result.FinalYearCleanPercent, *Result.Reason.ToString());
	for (const FWindwardQuotientMove& Move : Result.Moves)
	{
		UE_LOG(LogTemp, Display, TEXT("Windward game over | month %d, Quotient %+.1f: %s"), Move.Month, Move.Change, *Move.Cause.ToString());
	}
	UE_LOG(LogTemp, Display, TEXT("Windward game over | CO2 %.0f t, %.0f t if coal had made all the power"), Result.CO2UsedTonnes, Result.CO2IfAllCoalTonnes);
	OnGameEnded.Broadcast(Result.bWon, Result.Reason);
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
	UE_LOG(LogTemp, Display, TEXT("Windward message, month %d | %s: %s"), static_cast<int32>(FMath::Max<int64>(TotalHours - 1, 0) / HoursPerMonth()) + 1, Speaker, Text);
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
	const FWindwardBuilding* B = FindBuilding(CellBuilding.Get(Cell));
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

float AWindwardSimulation::GetPollutionAt(FIntPoint Cell) const { return InBounds(Cell) ? PollutionLayer.Get(Cell) : 0.0f; }
int32 AWindwardSimulation::GetNoiseAt(FIntPoint Cell) const { return InBounds(Cell) ? NoiseLayer.Get(Cell) : 0; }
EWindwardZone AWindwardSimulation::GetZoneAt(FIntPoint Cell) const { return InBounds(Cell) ? static_cast<EWindwardZone>(ZoneLayer.Get(Cell)) : EWindwardZone::None; }
bool AWindwardSimulation::HasRoad(FIntPoint Cell) const { return InBounds(Cell) && RoadLayer.Get(Cell); }
bool AWindwardSimulation::HasPowerLine(FIntPoint Cell) const { return InBounds(Cell) && LineLayer.Get(Cell); }

bool AWindwardSimulation::IsCellPowered(FIntPoint Cell) const
{
	if (!InBounds(Cell))
	{
		return false;
	}
	const int32 Net = NetworkOf.Get(Cell);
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
		return B->IsCoalRunning() ? Metrics.FromCoalKW : 0.0f;
	}
	return IsUnderWater(*B) ? 0.0f : OutputNow(*B, IsDaylight(Metrics.Hour) ? SolarDaylightFactor : 0.0f, WindFactor());
}

float AWindwardSimulation::GetCarbonPaybackMonths(int32 BuildingId) const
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
		AvgKW = B->MaxOutputKW * SolarDaylightFactor * (SunsetHour - SunriseHour) / 24.0f;
	}
	else if (B->Data->Role == EWindwardRole::Wind)
	{
		const float MediumChance = FMath::Max(0.0f, 1.0f - CalmDayChance - StrongDayChance);
		AvgKW = B->MaxOutputKW * (CalmDayChance * WindFactors.X + MediumChance * WindFactors.Y + StrongDayChance * WindFactors.Z);
	}
	// Only power the town uses replaces coal.
	AvgKW = FMath::Min(AvgKW, TownDemandKW());
	const float TonnesPerMonth = AvgKW * HoursPerCalendarMonth / 1000.0f * CoalReferenceCO2PerMWh;
	return TonnesPerMonth > 0.0f ? Left / TonnesPerMonth : -1.0f;
}

// ============================================================ Helpers

FWindwardBuilding* AWindwardSimulation::FindBuilding(int32 Id)
{
	const int32* Index = IdToIndex.Find(Id);
	return Index ? &Buildings[*Index] : nullptr;
}

const FWindwardBuilding* AWindwardSimulation::FindBuilding(int32 Id) const
{
	const int32* Index = IdToIndex.Find(Id);
	return Index ? &Buildings[*Index] : nullptr;
}

void AWindwardSimulation::RebuildIdIndex()
{
	IdToIndex.Reset();
	for (int32 i = 0; i < Buildings.Num(); ++i)
	{
		IdToIndex.Add(Buildings[i].Id, i);
	}
}

bool AWindwardSimulation::GridBlocked(const FIntPoint& C) const
{
	if (!GridManager)
	{
		return false;
	}
	if (bBounded)
	{
		return !GridManager->IsCellValidAndFree(C);
	}
	const bool* Occupied = GridManager->OccupancyMap.Find(C);
	return Occupied && *Occupied;
}

void AWindwardSimulation::SetGridOccupied(const FIntPoint& C, bool bOccupied)
{
	if (!GridManager)
	{
		return;
	}
	if (bBounded)
	{
		GridManager->SetCellOccupied(C, bOccupied);
	}
	else
	{
		GridManager->OccupancyMap.FindOrAdd(C) = bOccupied;
	}
}

EWindwardTerrain AWindwardSimulation::GetTerrainAt(FIntPoint Cell) const
{
	if (!bUseNoiseTerrain || FMath::Max(FMath::Abs(Cell.X - Width / 2), FMath::Abs(Cell.Y - Height / 2)) <= GuaranteedLandRadius)
	{
		return EWindwardTerrain::Land;
	}
	// Two octaves of Perlin noise, offset by the seed, so every cell's terrain is known without storing it.
	const float Scale = 1.0f / FMath::Max(NoiseFeatureSize, 1.0f);
	const FVector2D Offset(static_cast<double>(RandomSeed % 1000) * 17.31, static_cast<double>(RandomSeed % 997) * 11.07);
	const FVector2D P(Cell.X * Scale, Cell.Y * Scale);
	const float N = 0.7f * FMath::PerlinNoise2D(P + Offset) + 0.3f * FMath::PerlinNoise2D(P * 2.7 + Offset * 0.5);
	return N < WaterBelow ? EWindwardTerrain::Water : N > HillsAbove ? EWindwardTerrain::Hill : EWindwardTerrain::Land;
}

void AWindwardSimulation::PreviewPlume(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, TArray<FIntPoint>& OutCells, TArray<float>& OutPollution) const
{
	OutCells.Reset();
	OutPollution.Reset();
	if (!Data || Data->Pollution <= 0.0f)
	{
		return;
	}
	const FIntPoint Size = bRotated ? FIntPoint(Data->Footprint.Y, Data->Footprint.X) : Data->Footprint;
	ForEachPlumeCell(Origin, Size, Data->Pollution, Data->PollutionRadius, [&](const FIntPoint& C, float Amount)
	{
		OutCells.Add(C);
		OutPollution.Add(FMath::Min(Amount, 100.0f));
	});
}

void AWindwardSimulation::PreviewPlumeOfBuilding(int32 BuildingId, TArray<FIntPoint>& OutCells, TArray<float>& OutPollution) const
{
	OutCells.Reset();
	OutPollution.Reset();
	const FWindwardBuilding* B = FindBuilding(BuildingId);
	if (!B || PollutionNow(*B) <= 0.0f)
	{
		return;
	}
	ForEachPlumeCell(B->Origin, B->Size, PollutionNow(*B), B->Data->PollutionRadius, [&](const FIntPoint& C, float Amount)
	{
		OutCells.Add(C);
		OutPollution.Add(FMath::Min(Amount, 100.0f));
	});
}

bool AWindwardSimulation::IsSource(const FWindwardBuilding& B) const
{
	if (!B.IsBuilt())
	{
		return false;
	}
	switch (B.Data->Role)
	{
	case EWindwardRole::Solar:
	case EWindwardRole::Wind:      return true;
	case EWindwardRole::CoalPlant: return B.IsCoalRunning();
	case EWindwardRole::Home:      return B.bRooftopSolar && B.bLivedIn;
	default:                       return false;
	}
}

AWindwardSimulation::FBattery AWindwardSimulation::GetBattery(const FWindwardBuilding& B) const
{
	if (B.IsBuilt() && B.Data->Role == EWindwardRole::Battery)
	{
		return { B.Data->BatteryCapacityKWh, B.Data->BatteryRateKW, B.Data->BatteryEfficiency };
	}
	if (B.IsBuilt() && B.CoalStage == EWindwardCoalStage::Repurposed)
	{
		return { RepurposeBatteryKWh, RepurposeBatteryKW, RepurposeBatteryEfficiency };
	}
	return FBattery();
}

float AWindwardSimulation::PollutionNow(const FWindwardBuilding& B) const
{
	if (B.Data->Role != EWindwardRole::CoalPlant)
	{
		return B.Data->Pollution;
	}
	return !B.IsCoalRunning() ? 0.0f : B.CoalStage == EWindwardCoalStage::BackupOnly ? B.Data->Pollution * CoalBackupPollution : B.Data->Pollution;
}

float AWindwardSimulation::PowerUse(const FWindwardBuilding& B) const
{
	if (!B.IsBuilt())
	{
		return 0.0f;
	}
	if (B.Data->Role == EWindwardRole::Home)
	{
		return B.bLivedIn ? B.Data->PowerUseKW * (B.bInsulated ? InsulatedPowerMultiplier : 1.0f) : 0.0f;
	}
	return B.Data->PowerUseKW;
}

float AWindwardSimulation::HomeLightingUse(const FWindwardBuilding& B) const
{
	return B.Data->Role == EWindwardRole::Home && B.bLivedIn && B.IsBuilt() ? HomeLightingKW * GetHouseholds(B) : 0.0f;
}

float AWindwardSimulation::UseAt(const FWindwardBuilding& B, bool bEvening) const
{
	if (!bEvening)
	{
		return PowerUse(B);
	}
	const float Use = PowerUse(B) + HomeLightingUse(B);
	const FWindwardActiveEvent* Heat = FindActiveEvent(EWindwardEventType::Heatwave);
	if (!Heat || Use <= 0.0f)
	{
		return Use;
	}
	bool bNearPark = false;
	if (B.Data->Role == EWindwardRole::Home)
	{
		for (const FWindwardBuilding& Park : Buildings)
		{
			if (Park.Data->Role != EWindwardRole::Park || !Park.IsBuilt())
			{
				continue;
			}
			for (int32 Y = B.Origin.Y; Y < B.Origin.Y + B.Size.Y; ++Y)
			{
				for (int32 X = B.Origin.X; X < B.Origin.X + B.Size.X; ++X)
				{
					bNearPark |= RingDistance(Park, FIntPoint(X, Y)) <= HeatParkRadius;
				}
			}
		}
	}
	return Use * (1.0f + Heat->Amount * (bNearPark ? HeatParkShare : 1.0f));
}

int32 AWindwardSimulation::GetHouseholds(const FWindwardBuilding& B) const
{
	return FMath::Max(1, B.Data->Residents / FMath::Max(1, ResidentsPerHousehold));
}

float AWindwardSimulation::GetTownDemandKW(bool bEvening) const
{
	float Total = 0.0f;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.NetworkId != INDEX_NONE)
		{
			Total += UseAt(B, bEvening);
		}
	}
	if (bEvening)
	{
		const FWindwardActiveEvent* Heat = FindActiveEvent(EWindwardEventType::Heatwave);
		for (const int32 Count : NetworkStreetlights)
		{
			Total += Count * StreetlightKW * (Heat ? 1.0f + Heat->Amount : 1.0f);
		}
	}
	return Total;
}

float AWindwardSimulation::TownDemandKW() const
{
	float Total = 0.0f;
	for (const FWindwardBuilding& B : Buildings)
	{
		Total += PowerUse(B);
	}
	return Total;
}

int32 AWindwardSimulation::HoursSimulatedInMonthOf(int64 HourIndex) const
{
	const int32 PerMonth = HoursPerMonth();
	const bool bFirstMonth = HourIndex / PerMonth == StartHour / PerMonth;
	return bFirstMonth ? PerMonth - StartHour % PerMonth : PerMonth;
}

float AWindwardSimulation::MonthScale() const
{
	return HoursPerCalendarMonth / HoursSimulatedInMonthOf(TotalHours);
}

float AWindwardSimulation::OutputNow(const FWindwardBuilding& B, float SunFactor, float WindF) const
{
	if (!B.IsBuilt())
	{
		return 0.0f;
	}
	switch (B.Data->Role)
	{
	case EWindwardRole::Solar: return B.MaxOutputKW * SunFactor;
	case EWindwardRole::Wind:  return B.MaxOutputKW * WindF;
	case EWindwardRole::Home:  return (B.bRooftopSolar && B.bLivedIn) ? RooftopSolarKW * SunFactor : 0.0f;
	default:                   return 0.0f;
	}
}

float AWindwardSimulation::WindFactor() const
{
	return TodayWind == EWindwardWind::Calm ? WindFactors.X : TodayWind == EWindwardWind::Medium ? WindFactors.Y : WindFactors.Z;
}

bool AWindwardSimulation::IsConductor(const FIntPoint& C) const
{
	return CellBuilding.Get(C) != INDEX_NONE || LineLayer.Get(C) || (bRoadsCarryPower && RoadLayer.Get(C));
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
			const FIntPoint I = C;
			if (ZoneLayer.Get(I) != static_cast<uint8>(Zone) || CellBuilding.Get(I) != INDEX_NONE || RoadLayer.Get(I) || LineLayer.Get(I)) return false;
			if (GridBlocked(C) || IsKeptForRoad(C)) return false;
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
	return StepRandomStream(Seed);
}

float AWindwardSimulation::NextWeatherRandom()
{
	return StepRandomStream(WeatherSeed);
}

void AWindwardSimulation::SetTariff(EWindwardTariff NewTariff)
{
	if (NewTariff != Tariff)
	{
		GiveNotes(EWindwardNoteTrigger::PriceChange);
	}
	Tariff = NewTariff;
}

float AWindwardSimulation::GetTariffPrice(EWindwardTariff ForTariff) const
{
	switch (ForTariff)
	{
	case EWindwardTariff::Cheap:    return CheapPricePerMWh;
	case EWindwardTariff::FullCost: return FullCostPricePerMWh;
	default:                        return FairPricePerMWh;
	}
}

// ============================================================ Green loan and Clean Islands Grant

bool AWindwardSimulation::CanTakeLoan(int32 Amount, FText& OutReason) const
{
	if (bGameOver)
	{
		OutReason = LOCTEXT("LoanGameOver", "The game is over.");
		return false;
	}
	if (Amount <= 0 || LoanOwed + Amount > LoanMaxOwed)
	{
		OutReason = FText::Format(LOCTEXT("LoanMax", "You can owe {0} at most."), FText::AsNumber(LoanMaxOwed));
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::TakeLoan(int32 Amount)
{
	FText Reason;
	if (!CanTakeLoan(Amount, Reason))
	{
		return false;
	}
	const double Rate = LoanInterestPerYear / 12.0;
	const int32 Payments = FMath::Max(1, LoanPayments);
	const double Payment = Rate > 0.0 ? Amount * Rate / (1.0 - FMath::Pow(1.0 + Rate, -static_cast<double>(Payments))) : static_cast<double>(Amount) / Payments;
	LoanOwed += Amount;
	LoanOwedNew += Amount;
	LoanPayment += Payment;
	LoanPaymentNew += Payment;
	AddLedger(TEXT("Loan"), LOCTEXT("LedgerLoan", "Green loan"), Amount, true);
	return true;
}

int32 AWindwardSimulation::GetLoanRepayCost(int32 Amount) const
{
	return FMath::Clamp(Amount, 0, static_cast<int32>(FMath::RoundToInt(LoanOwed)));
}

bool AWindwardSimulation::CanRepayLoan(int32 Amount, FText& OutReason) const
{
	const int32 Cost = GetLoanRepayCost(Amount);
	if (bGameOver)
	{
		OutReason = LOCTEXT("RepayGameOver", "The game is over.");
		return false;
	}
	if (Cost <= 0)
	{
		OutReason = LOCTEXT("RepayNothing", "Nothing to repay.");
		return false;
	}
	if (Metrics.Money < Cost)
	{
		OutReason = LOCTEXT("RepayNoMoney", "Not enough money.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::RepayLoan(int32 Amount)
{
	FText Reason;
	const int32 Cost = GetLoanRepayCost(Amount);
	if (!CanRepayLoan(Amount, Reason) || !TrySpend(Cost, TEXT("LoanRepaid"), LOCTEXT("LedgerLoanRepaid", "Loan repaid early")))
	{
		return false;
	}
	if (LoanOwed - Cost < 0.5)
	{
		// Less than half a coin left: paid off.
		ClearLoan();
		return true;
	}
	const double Left = (LoanOwed - Cost) / LoanOwed;
	LoanOwed *= Left;
	LoanOwedNew *= Left;
	LoanPayment *= Left;
	LoanPaymentNew *= Left;
	return true;
}

int32 AWindwardSimulation::StepLoan()
{
	// Only what was owed before this month has interest and a payment; the rest starts next month.
	const double OldOwed = (LoanOwed - LoanOwedNew) * (1.0 + LoanInterestPerYear / 12.0);
	const double Due = FMath::Min(LoanPayment - LoanPaymentNew + LoanCoinCarry, OldOwed);
	const int32 Paid = FMath::Max(0, static_cast<int32>(FMath::RoundToInt(Due)));
	LoanCoinCarry = Due - Paid;
	LoanOwed = OldOwed - Paid + LoanOwedNew;
	if (OldOwed - Paid < 0.5)
	{
		// The old part is paid off, so only this month's borrowing (if any) is left.
		LoanOwed = LoanOwedNew;
		LoanPayment = LoanPaymentNew;
		LoanCoinCarry = 0.0;
	}
	LoanOwedNew = 0.0;
	LoanPaymentNew = 0.0;
	return Paid;
}

void AWindwardSimulation::ClearLoan()
{
	LoanOwed = 0.0;
	LoanPayment = 0.0;
	LoanOwedNew = 0.0;
	LoanPaymentNew = 0.0;
	LoanCoinCarry = 0.0;
}

float AWindwardSimulation::GetGrantCleanPercent() const
{
	return CleanMonths.Num() >= GrantCleanMonths ? AverageCleanPercent(GrantCleanMonths) : 0.0f;
}

bool AWindwardSimulation::IsCoalClosedByTown() const
{
	bool bAnyCoal = false;
	for (const FWindwardBuilding& B : Buildings)
	{
		if (B.Data && B.Data->Role == EWindwardRole::CoalPlant)
		{
			if (B.IsCoalRunning() || B.bForcedClosed)
			{
				return false;
			}
			bAnyCoal = true;
		}
	}
	return bAnyCoal;
}

bool AWindwardSimulation::CanApplyForGrant(EWindwardGrantPromise Promise, FText& OutReason) const
{
	if (GrantStatus != EWindwardGrantStatus::NotTaken)
	{
		OutReason = LOCTEXT("GrantOnce", "Only one grant a term.");
		return false;
	}
	if (bGameOver)
	{
		OutReason = LOCTEXT("GrantGameOver", "The game is over.");
		return false;
	}
	if (CurrentLedger.Month < GrantOpensInMonth)
	{
		OutReason = FText::Format(LOCTEXT("GrantNotOpen", "Opens in month {0}."), GrantOpensInMonth);
		return false;
	}
	if (Metrics.Money < GrantMinMoney)
	{
		OutReason = FText::Format(LOCTEXT("GrantMoney", "Needs {0} coins in hand."), GrantMinMoney);
		return false;
	}
	if (GetAverageSupport() < GrantMinSupport)
	{
		OutReason = FText::Format(LOCTEXT("GrantSupport", "Needs average Support of {0} (now {1})."),
			FMath::CeilToInt(GrantMinSupport), FMath::FloorToInt(GetAverageSupport()));
		return false;
	}
	if (GetAverageAwareness() < GrantMinAwareness)
	{
		OutReason = FText::Format(LOCTEXT("GrantAwareness", "Needs average Awareness of {0} (now {1})."),
			FMath::CeilToInt(GrantMinAwareness), FMath::FloorToInt(GetAverageAwareness()));
		return false;
	}
	if (Promise == EWindwardGrantPromise::CoalClosed && !IsCoalClosedByTown()
		&& !Buildings.ContainsByPredicate([](const FWindwardBuilding& B) { return B.Data && B.Data->Role == EWindwardRole::CoalPlant && B.IsCoalRunning(); }))
	{
		// No plant, or it was closed by force: this promise could never be kept.
		OutReason = LOCTEXT("GrantNoCoal", "No coal plant left to close.");
		return false;
	}
	OutReason = FText::GetEmpty();
	return true;
}

bool AWindwardSimulation::ApplyForGrant(EWindwardGrantPromise Promise)
{
	FText Reason;
	if (!CanApplyForGrant(Promise, Reason))
	{
		return false;
	}
	GrantStatus = EWindwardGrantStatus::Active;
	GrantPromise = Promise;
	GrantDeadlineMonth = FMath::Min(CurrentLedger.Month + GrantDeadlineMonths, GetTermMonths());
	AddLedger(TEXT("Grant"), LOCTEXT("LedgerGrant", "Clean Islands Grant"), GrantAmount, true);
	return true;
}

void AWindwardSimulation::CheckGrantPromise()
{
	if (GrantStatus != EWindwardGrantStatus::Active)
	{
		return;
	}
	const bool bKept = GrantPromise == EWindwardGrantPromise::CoalClosed ? IsCoalClosedByTown() : GetGrantCleanPercent() >= GrantCleanTarget;
	if (bKept)
	{
		GrantStatus = EWindwardGrantStatus::Kept;
		Say(TEXT("Clean Islands Grant"), TEXT("You kept your promise. The grant is yours to keep."), NAME_None);
	}
	else if (CurrentLedger.Month >= GrantDeadlineMonth)
	{
		GrantStatus = EWindwardGrantStatus::Missed;
		AddLedger(TEXT("GrantClawback"), LOCTEXT("LedgerGrantClawback", "Grant paid back"), -GrantClawback, true);
		Say(TEXT("Clean Islands Grant"), *FString::Printf(TEXT("The promise was not kept in time. The town paid back %d coins."), GrantClawback), NAME_None);
	}
}

void AWindwardSimulation::AddLedger(FName Key, const FText& Label, int32 Amount, bool bOneOff)
{
	if (Amount == 0)
	{
		return;
	}
	Metrics.Money += Amount;
	FWindwardLedgerLine* Line = CurrentLedger.Lines.FindByPredicate(
		[&](const FWindwardLedgerLine& L) { return L.Key == Key && L.bOneOff == bOneOff; });
	if (!Line)
	{
		Line = &CurrentLedger.Lines.Add_GetRef({ Key, Label, 0, bOneOff });
	}
	Line->Amount += Amount;
}

bool AWindwardSimulation::TrySpend(int32 Amount, FName Key, const FText& Label)
{
	if (Metrics.Money < Amount)
	{
		return false;
	}
	AddLedger(Key, Label, -Amount, true);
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

	auto AttachCoalSmoke = [&](AActor* TargetActor)
	{
		if (!TargetActor || B.Data->Role != EWindwardRole::CoalPlant)
		{
			return;
		}
		UParticleSystem* SmokeSys = LoadObject<UParticleSystem>(nullptr, GCoalSmokeParticlePath);
		if (!SmokeSys)
		{
			return;
		}
		USceneComponent* AttachTarget = TargetActor->GetRootComponent();
		TArray<USceneComponent*> Comps;
		TargetActor->GetComponents<USceneComponent>(Comps);
		for (USceneComponent* C : Comps)
		{
			if (C && C->ComponentHasTag(WindwardPlaceholderArt::SmokeTag))
			{
				AttachTarget = C;
				break;
			}
		}
		if (UParticleSystemComponent* PSC = NewObject<UParticleSystemComponent>(TargetActor, TEXT("CoalSmokePSC")))
		{
			PSC->SetupAttachment(AttachTarget);
			PSC->SetMobility(EComponentMobility::Movable);
			PSC->SetTemplate(SmokeSys);
			if (AttachTarget == TargetActor->GetRootComponent())
			{
				const FBoxSphereBounds RootBounds = TargetActor->GetRootComponent()->Bounds;
				PSC->SetRelativeLocation(FVector(0.0f, 0.0f, RootBounds.BoxExtent.Z > 1.0f ? RootBounds.BoxExtent.Z * 2.0f : 3.25f * Tile));
			}
			else
			{
				PSC->SetRelativeLocation(FVector::ZeroVector);
			}
			PSC->SetWorldScale3D(FVector(4.0f));
			PSC->SetWorldRotation(FRotator(0.0f, Metrics.SmokeDriftDegrees, 0.0f));
			PSC->RegisterComponent();
			TargetActor->AddInstanceComponent(PSC);
			if (B.IsCoalRunning())
			{
				PSC->Activate(true);
			}
			else
			{
				PSC->Deactivate();
			}
		}
	};

	auto RefreshAdjacentPowerLines = [&]()
	{
		for (int32 Y = B.Origin.Y - 1; Y <= B.Origin.Y + B.Size.Y; ++Y)
		{
			for (int32 X = B.Origin.X - 1; X <= B.Origin.X + B.Size.X; ++X)
			{
				const FIntPoint Adj(X, Y);
				if (HasPowerLine(Adj))
				{
					SpawnPowerLineVisual(Adj);
				}
			}
		}
	};

	UStaticMesh* Mesh = B.Data->Mesh;
	const bool bPlaceholder = Mesh == nullptr;

	// No art yet: a low-poly model built from basic shapes, facing the road.
	if (bPlaceholder && bLowPolyPlaceholders)
	{
		UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
		if (AActor* Model = WindwardPlaceholderArt::Spawn(World, B.Data, Center, B.FacingYaw, Tile, B.Id, Flat))
		{
#if WITH_EDITOR
			Model->SetActorLabel(FString::Printf(TEXT("WW_%s_%d"), *B.Data->GetName(), B.Id));
#endif
			B.Visual = Model;
			AttachCoalSmoke(Model);
			UpdateVisual(B);
			RefreshAdjacentPowerLines();
			if (B.Data->Role == EWindwardRole::Wind)
			{
				LastSpinWind = -1;   // set the new turbine's speed on the next tick
			}
			if (!B.IsBuilt())
			{
				Model->SetActorScale3D(FVector(1.0f, 1.0f, 0.05f));
			}
			else if (BuildPopSeconds > 0.0f && bStartingTownPlaced)
			{
				Model->SetActorScale3D(FVector(1.0f, 1.0f, 0.05f));
				Pops.Add({ Model, 0.0f, FVector::OneVector });
			}
			return;
		}
	}
	if (bPlaceholder)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, GCubePath);
	}
	if (!Mesh)
	{
		return;
	}

	FTransform Xform;
	FVector BaseScale = FVector::OneVector;
	if (bPlaceholder)
	{
		const float H = B.Data->PlaceholderHeight * Tile;
		BaseScale = FVector(B.Size.X * Tile * 0.9f / 100.0f, B.Size.Y * Tile * 0.9f / 100.0f, H / 100.0f);
		Xform = FTransform(FRotator::ZeroRotator, Center + FVector(0.0f, 0.0f, H * 0.5f), BaseScale);
	}
	else
	{
		// Auto-fit custom FBX/StaticMesh to B.Size * Tile with lowest Z flush at Z = 0.
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const FVector MeshSize = Bounds.BoxExtent * 2.0f;
		const bool bSwappedYaw = FMath::IsNearlyEqual(FMath::Abs(FMath::Sin(FMath::DegreesToRadians(B.FacingYaw))), 1.0f, 0.1f);
		const float AvailX = (bSwappedYaw ? B.Size.Y : B.Size.X) * Tile * 0.90f;
		const float AvailY = (bSwappedYaw ? B.Size.X : B.Size.Y) * Tile * 0.90f;
		const float UniformScale = FMath::Min(AvailX / FMath::Max(MeshSize.X, 0.01f), AvailY / FMath::Max(MeshSize.Y, 0.01f));
		BaseScale = FVector(UniformScale);
		const FRotator YawRot(0.0f, B.FacingYaw, 0.0f);
		const FVector LocalMinOffset(-Bounds.Origin.X, -Bounds.Origin.Y, -(Bounds.Origin.Z - Bounds.BoxExtent.Z));
		const FVector FinalLoc = Center + YawRot.RotateVector(LocalMinOffset) * UniformScale;
		Xform = FTransform(YawRot, FinalLoc, BaseScale);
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

		if (!bPlaceholder && !B.Data->Material)
		{
			UMaterialInterface* TintMat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
			if (!TintMat)
			{
				TintMat = LoadObject<UMaterialInterface>(nullptr, GBasicShapeMaterialPath);
			}
			if (TintMat)
			{
				const int32 NumMats = FMath::Max(1, MeshComp->GetNumMaterials());
				for (int32 Slot = 0; Slot < NumMats; ++Slot)
				{
					if (UMaterialInstanceDynamic* MID = MeshComp->CreateAndSetMaterialInstanceDynamicFromMaterial(Slot, TintMat))
					{
						MID->SetVectorParameterValue(TEXT("Color"), B.Data->GetCategoryColor());
						MID->SetVectorParameterValue(TEXT("BaseColor"), B.Data->GetCategoryColor());
					}
				}
			}
		}
		else
		{
			UMaterialInterface* Mat = B.Data->Material ? B.Data->Material.Get() : LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
			if (!Mat)
			{
				Mat = LoadObject<UMaterialInterface>(nullptr, GFallbackSolidMaterialPath);
			}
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
	}

	B.Visual = Actor;
	AttachCoalSmoke(Actor);
	UpdateVisual(B);
	RefreshAdjacentPowerLines();
	if (BuildPopSeconds > 0.0f && bStartingTownPlaced)
	{
		Actor->SetActorScale3D(FVector(BaseScale.X, BaseScale.Y, BaseScale.Z * 0.05f));
		Pops.Add({ Actor, 0.0f, BaseScale });
	}
}

void AWindwardSimulation::UpdateVisual(const FWindwardBuilding& B)
{
	AActor* Actor = B.Visual.Get();
	if (!Actor || !B.Data)
	{
		return;
	}
	const bool bGreyedOut = (B.Data->Role == EWindwardRole::Home && !B.bLivedIn) || (B.Data->Role == EWindwardRole::CoalPlant && !B.IsCoalRunning() && GetBatteryCapacityKWh(B) <= 0.0f);
	const FLinearColor Grey(0.35f, 0.33f, 0.31f);

	UpdateRooftopSolarVisual(B);
	if (B.Data->Role == EWindwardRole::CoalPlant)
	{
		if (UParticleSystemComponent* PSC = Actor->FindComponentByClass<UParticleSystemComponent>())
		{
			if (B.IsCoalRunning())
			{
				if (!PSC->IsActive())
				{
					PSC->Activate(true);
				}
			}
			else
			{
				PSC->Deactivate();
			}
		}
	}
	const bool bOverlayTint = Overlay == EWindwardOverlay::Power || Overlay == EWindwardOverlay::Happiness;

	// Low-poly placeholder: every part remembers its own colour. Body parts go grey when run-down / closed;
	// info views recolour the whole model (details a shade darker) and the colours come back when the view is off.
	TArray<UStaticMeshComponent*> Parts;
	Actor->GetComponents<UStaticMeshComponent>(Parts);
	bool bHasBodyParts = false;
	const FLinearColor OverlayColor = bOverlayTint ? GetOverlayColor(B) : FLinearColor::Black;
	for (UStaticMeshComponent* Part : Parts)
	{
		FLinearColor Own;
		if (!WindwardPlaceholderArt::GetBodyColor(Part, Own))
		{
			continue;
		}
		const bool bBody = Part->ComponentHasTag(WindwardPlaceholderArt::BodyTag);
		bHasBodyParts |= bBody;
		FLinearColor Color = Own;
		if (bOverlayTint)
		{
			Color = bBody ? OverlayColor : OverlayColor * 0.55f;
			Color.A = 1.0f;
		}
		else if (bBody && bGreyedOut)
		{
			Color = Grey;
		}
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)))
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}
	if (bHasBodyParts)
	{
		return;
	}

	// Single cube placeholder.
	AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Actor);
	UMaterialInstanceDynamic* MID = MeshActor && MeshActor->GetStaticMeshComponent() ? Cast<UMaterialInstanceDynamic>(MeshActor->GetStaticMeshComponent()->GetMaterial(0)) : nullptr;
	if (!MID)
	{
		return;
	}
	const FLinearColor Color = bGreyedOut ? Grey : B.Data->GetCategoryColor();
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
	if (const TWeakObjectPtr<AActor>* Existing = RoadVisuals.Find(Cell))
	{
		if (Existing->IsValid())
		{
			return;
		}
	}
	const float Tile = GridManager->TileSize;
	const FVector BaseScale(Tile / 100.0f, Tile / 100.0f, 1.0f);
	const FVector SpawnLoc = GridManager->GridToWorld(Cell) + FVector(0.0f, 0.0f, 2.0f);
	const FTransform Xform(FRotator::ZeroRotator, SpawnLoc, BaseScale);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AStaticMeshActor* Road = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xform, Params))
	{
		UStaticMeshComponent* MeshComp = Road->GetStaticMeshComponent();
		MeshComp->SetMobility(EComponentMobility::Movable);
		MeshComp->SetStaticMesh(Plane);
		MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		MeshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
		MeshComp->SetCastShadow(false);
		// Flat dark asphalt until M_RoadTile compiles again (it falls back to the engine's default material).
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
		if (!Mat)
		{
			Mat = LoadObject<UMaterialInterface>(nullptr, GRoadMaterialPath);
		}
		if (Mat)
		{
			if (UMaterialInstanceDynamic* MID = MeshComp->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat))
			{
				MID->SetVectorParameterValue(TEXT("Color"), GAsphalt);
				MID->SetScalarParameterValue(TEXT("UVTileLength"), 1.0f);
			}
		}
#if WITH_EDITOR
		Road->SetActorLabel(FString::Printf(TEXT("WW_Road_%d_%d"), Cell.X, Cell.Y));
#endif
		RoadVisuals.Add(Cell, Road);
		if (BuildPopSeconds > 0.0f && bStartingTownPlaced)
		{
			Road->SetActorScale3D(FVector(BaseScale.X, BaseScale.Y, BaseScale.Z * 0.05f));
			Pops.Add({ Road, 0.0f, BaseScale });
		}
	}
}

void AWindwardSimulation::OrientRoadVisual(const FIntPoint& Cell)
{
	const TWeakObjectPtr<AActor>* Found = RoadVisuals.Find(Cell);
	AActor* Road = Found ? Found->Get() : nullptr;
	if (!Road)
	{
		return;
	}
	// The road texture runs along local X: turn it 90 degrees on roads that run along Y.
	const bool bAlongX = HasRoad(Cell + FIntPoint(1, 0)) || HasRoad(Cell - FIntPoint(1, 0));
	const bool bAlongY = HasRoad(Cell + FIntPoint(0, 1)) || HasRoad(Cell - FIntPoint(0, 1));
	Road->SetActorRotation(FRotator(0.0f, (bAlongY && !bAlongX) ? 90.0f : 0.0f, 0.0f));
}

bool AWindwardSimulation::RemoveRoadCell(FIntPoint Cell)
{
	if (!InBounds(Cell) || !RoadLayer.Get(Cell))
	{
		return false;
	}
	RoadLayer.Set(Cell, 0);
	LineLayer.Set(Cell, 0);
	DestroyPowerLineVisual(Cell);
	RefreshPowerLineAndNeighbors(Cell);
	if (TWeakObjectPtr<AActor>* Found = RoadVisuals.Find(Cell))
	{
		if (AActor* Road = Found->Get())
		{
			Road->Destroy();
		}
		RoadVisuals.Remove(Cell);
	}
	if (CellBuilding.Get(Cell) == INDEX_NONE)
	{
		SetGridOccupied(Cell, false);
	}
	for (const FIntPoint& D : GDirs)
	{
		OrientRoadVisual(Cell + D);
	}

	// Zones only live beside roads: drop the ones this road was holding up.
	TArray<FIntPoint> Orphaned;
	for (const TPair<FIntPoint, uint8>& Z : ZoneLayer.Cells)
	{
		if (FMath::Abs(Z.Key.X - Cell.X) + FMath::Abs(Z.Key.Y - Cell.Y) <= ZoneDepth * 2 && !IsNearRoad(Z.Key))
		{
			Orphaned.Add(Z.Key);
		}
	}
	for (const FIntPoint& C : Orphaned)
	{
		ZoneLayer.Set(C, 0);
	}

	bNetworkDirty = true;
	bEnvironmentDirty = true;
	bRoadGridDirty = true;
	RebuildNonRoadGroundTiles();
	RefreshMetrics();
	return true;
}

void AWindwardSimulation::RebuildNonRoadGroundTiles()
{
	if (!GridManager || !GridManager->NonRoadGroundISM)
	{
		return;
	}

	UInstancedStaticMeshComponent* ISM = GridManager->NonRoadGroundISM;
	ISM->ClearInstances();

	const float GroundZ = GridManager->GetGroundZ();
	const FVector TileScale(GridManager->TileSize / 100.0f, GridManager->TileSize / 100.0f, 1.0f);

	for (int32 Y = 0; Y < GridManager->GridSizeY; ++Y)
	{
		for (int32 X = 0; X < GridManager->GridSizeX; ++X)
		{
			const FIntPoint Cell(X, Y);
			if (!HasRoad(Cell))
			{
				FVector Center = GridManager->GridToWorld(Cell);
				Center.Z = GroundZ + 1.5f;
				ISM->AddInstance(FTransform(FRotator::ZeroRotator, Center, TileScale), true);
			}
		}
	}
}

bool AWindwardSimulation::SideTouchesRoad(const FIntPoint& Origin, const FIntPoint& Size, const FIntPoint& Dir) const
{
	if (Dir.X != 0)
	{
		const int32 X = Dir.X > 0 ? Origin.X + Size.X : Origin.X - 1;
		for (int32 Y = Origin.Y; Y < Origin.Y + Size.Y; ++Y)
		{
			if (HasRoad(FIntPoint(X, Y))) return true;
		}
		return false;
	}
	const int32 Y = Dir.Y > 0 ? Origin.Y + Size.Y : Origin.Y - 1;
	for (int32 X = Origin.X; X < Origin.X + Size.X; ++X)
	{
		if (HasRoad(FIntPoint(X, Y))) return true;
	}
	return false;
}

bool AWindwardSimulation::FrontTouchesRoad(const FIntPoint& Origin, const FIntPoint& Size, bool bRotated) const
{
	// Unrotated art faces +X (front edge on an X side); rotated art faces +Y. Square footprints can face any side.
	const bool bSquare = Size.X == Size.Y;
	if (!bRotated || bSquare)
	{
		if (SideTouchesRoad(Origin, Size, FIntPoint(1, 0)) || SideTouchesRoad(Origin, Size, FIntPoint(-1, 0))) return true;
	}
	if (bRotated || bSquare)
	{
		if (SideTouchesRoad(Origin, Size, FIntPoint(0, 1)) || SideTouchesRoad(Origin, Size, FIntPoint(0, -1))) return true;
	}
	return false;
}

float AWindwardSimulation::ChooseFacingYaw(const FIntPoint& Origin, const FIntPoint& Size, bool bRotated) const
{
	const float DefaultYaw = bRotated ? 90.0f : 0.0f;
	if (!bRoadDrivenGrid)
	{
		return DefaultYaw;
	}
	struct FSide { FIntPoint Dir; float Yaw; };
	const FSide XSides[2] = { { FIntPoint(1, 0), 0.0f }, { FIntPoint(-1, 0), 180.0f } };
	const FSide YSides[2] = { { FIntPoint(0, 1), 90.0f }, { FIntPoint(0, -1), 270.0f } };
	const bool bSquare = Size.X == Size.Y;

	TArray<FSide, TInlineAllocator<4>> Order;
	Order.Append(bRotated ? YSides : XSides, 2);
	if (bSquare)
	{
		Order.Append(bRotated ? XSides : YSides, 2);
	}
	for (const FSide& S : Order)
	{
		if (SideTouchesRoad(Origin, Size, S.Dir))
		{
			return S.Yaw;
		}
	}
	return DefaultYaw;
}

bool AWindwardSimulation::FindRoadSnap(UWindwardBuildingData* Data, FIntPoint Cursor, bool bPreferRotated, FIntPoint& OutOrigin, bool& bOutRotated) const
{
	OutOrigin = Cursor;
	bOutRotated = bPreferRotated;
	if (!Data || HasRoad(Cursor))
	{
		return false;
	}

	// Nearest road straight out from the cursor in the four grid directions.
	const int32 Reach = ZoneDepth + FMath::Max(Data->Footprint.X, Data->Footprint.Y);
	int32 BestStep = MAX_int32;
	FIntPoint Side = FIntPoint::ZeroValue;   // from the road toward the building
	FIntPoint Road = FIntPoint::ZeroValue;
	for (const FIntPoint& D : GDirs)
	{
		for (int32 Step = 1; Step <= Reach && Step < BestStep; ++Step)
		{
			const FIntPoint R = Cursor - D * Step;
			if (HasRoad(R))
			{
				BestStep = Step;
				Side = D;
				Road = R;
				break;
			}
		}
	}
	if (BestStep == MAX_int32)
	{
		return false;
	}

	// Front faces the road: across an X road side the art stays unrotated, across a Y side it turns.
	const bool bSquare = Data->Footprint.X == Data->Footprint.Y;
	const bool bRot = bSquare ? bPreferRotated : (Side.Y != 0);
	const FIntPoint Size = bRot ? FIntPoint(Data->Footprint.Y, Data->Footprint.X) : Data->Footprint;

	FIntPoint O;
	if (Side.X != 0)
	{
		O.X = Side.X > 0 ? Road.X + 1 : Road.X - Size.X;
		O.Y = Cursor.Y - (Size.Y - 1) / 2;
	}
	else
	{
		O.Y = Side.Y > 0 ? Road.Y + 1 : Road.Y - Size.Y;
		O.X = Cursor.X - (Size.X - 1) / 2;
	}
	OutOrigin = O;
	bOutRotated = bRot;
	return true;
}

bool AWindwardSimulation::IsRoadSideCell(FIntPoint Cell) const
{
	return InBounds(Cell) && IsBuildable(Cell) && !RoadLayer.Get(Cell) && !LineLayer.Get(Cell)
		&& CellBuilding.Get(Cell) == INDEX_NONE && IsNearRoad(Cell);
}

void AWindwardSimulation::RebuildRoadGrid()
{
	bRoadGridDirty = false;
	if (!GridManager || !GetWorld())
	{
		return;
	}

	if (!RoadGridEmptyISM)
	{
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, GPlanePath);
		UMaterialInterface* Mat = RoadGridMaterial ? RoadGridMaterial.Get() : LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
		auto MakeISM = [&](const TCHAR* Name, const FLinearColor& Color) -> UInstancedStaticMeshComponent*
		{
			UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, Name);
			ISM->SetupAttachment(RootComponent);
			ISM->SetUsingAbsoluteLocation(true);
			ISM->SetUsingAbsoluteRotation(true);
			ISM->SetUsingAbsoluteScale(true);
			ISM->SetMobility(EComponentMobility::Movable);
			ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ISM->SetCastShadow(false);
			ISM->SetStaticMesh(Plane);
			ISM->RegisterComponent();
			ISM->SetWorldTransform(FTransform::Identity);
			if (Mat)
			{
				if (UMaterialInstanceDynamic* MID = ISM->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat))
				{
					MID->SetVectorParameterValue(TEXT("Color"), Color);
				}
			}
			return ISM;
		};
		RoadGridEmptyISM = MakeISM(TEXT("RoadGridEmpty"), RoadGridEmptyColor);
		RoadGridHomesISM = MakeISM(TEXT("RoadGridHomes"), RoadGridHomesColor);
		RoadGridIndustryISM = MakeISM(TEXT("RoadGridIndustry"), RoadGridIndustryColor);
	}

	RoadGridEmptyISM->ClearInstances();
	RoadGridHomesISM->ClearInstances();
	RoadGridIndustryISM->ClearInstances();
	if (!bRoadDrivenGrid || !bShowRoadGrid || Overlay == EWindwardOverlay::Pollution || Overlay == EWindwardOverlay::Noise || Overlay == EWindwardOverlay::Districts)
	{
		return;
	}

	// Cells beside each road, up to ZoneDepth deep, stopping at the next road (like Cities: Skylines zone strips).
	TSet<FIntPoint> Cells;
	for (const TPair<FIntPoint, uint8>& R : RoadLayer.Cells)
	{
		if (!R.Value)
		{
			continue;
		}
		for (const FIntPoint& D : GDirs)
		{
			for (int32 Step = 1; Step <= ZoneDepth; ++Step)
			{
				const FIntPoint C = R.Key + D * Step;
				if (RoadLayer.Get(C))
				{
					break;
				}
				if (IsRoadSideCell(C))
				{
					Cells.Add(C);
				}
			}
		}
	}

	const float Tile = GridManager->TileSize;
	const FVector Scale(Tile * RoadGridTileScale / 100.0f, Tile * RoadGridTileScale / 100.0f, 1.0f);
	for (const FIntPoint& C : Cells)
	{
		const FTransform Xform(FRotator::ZeroRotator, GridManager->GridToWorld(C) + FVector(0.0f, 0.0f, 1.0f), Scale);
		const EWindwardZone Zone = static_cast<EWindwardZone>(ZoneLayer.Get(C));
		UInstancedStaticMeshComponent* Target = Zone == EWindwardZone::Homes ? RoadGridHomesISM.Get()
			: Zone == EWindwardZone::Industry ? RoadGridIndustryISM.Get() : RoadGridEmptyISM.Get();
		Target->AddInstance(Xform, true);
	}
}

void AWindwardSimulation::RebuildPowerMarks()
{
	bPowerMarksDirty = false;
	if (!GridManager || !GetWorld())
	{
		return;
	}
	if (!PoweredLineISM)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, GCubePath);
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
		auto MakeISM = [&](const TCHAR* Name, const FLinearColor& Color)
		{
			UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, Name);
			ISM->SetupAttachment(RootComponent);
			ISM->SetUsingAbsoluteLocation(true);
			ISM->SetUsingAbsoluteRotation(true);
			ISM->SetUsingAbsoluteScale(true);
			ISM->SetMobility(EComponentMobility::Movable);
			ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ISM->SetCastShadow(false);
			ISM->SetStaticMesh(Cube);
			ISM->RegisterComponent();
			ISM->SetWorldTransform(FTransform::Identity);
			if (UMaterialInstanceDynamic* MID = Mat ? ISM->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat) : nullptr)
			{
				MID->SetVectorParameterValue(TEXT("Color"), Color);
			}
			return ISM;
		};
		PoweredLineISM = MakeISM(TEXT("PoweredLines"), PoweredLineColor);
		UnpoweredLineISM = MakeISM(TEXT("UnpoweredLines"), UnpoweredLineColor);
	}

	const float Tile = GridManager->TileSize;
	const float Thick = Tile * PowerMarkWidth / 100.0f;
	TArray<FTransform> Powered, Unpowered;
	for (const TPair<FIntPoint, uint8>& L : LineLayer.Cells)
	{
		const FIntPoint C = L.Key;
		if (!L.Value)
		{
			continue;
		}
		TArray<FTransform>& Out = IsCellPowered(C) ? Powered : Unpowered;
		const FVector Foot = GridManager->GridToWorld(C) + FVector(-Tile * 0.3f, -Tile * 0.3f, 0.0f);
		const FVector Top = Foot + FVector(0, 0, Tile * 0.6f);
		// The engine cube is 100 units wide, centred on its origin.
		Out.Emplace(FRotator::ZeroRotator, (Foot + Top) * 0.5f, FVector(Thick, Thick, Tile * 0.6f / 100.0f));
		for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(0, 1) })
		{
			if (HasPowerLine(C + D))
			{
				const FVector Step = GridManager->GridToWorld(C + D) - GridManager->GridToWorld(C);
				Out.Emplace(Step.Rotation(), Top + Step * 0.5f, FVector(Step.Size() / 100.0f, Thick, Thick));
			}
		}
	}
	PoweredLineISM->ClearInstances();
	UnpoweredLineISM->ClearInstances();
	PoweredLineISM->AddInstances(Powered, false, true);
	UnpoweredLineISM->AddInstances(Unpowered, false, true);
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
	if (bShowDebugWindArrows)
	{
		const FVector Corner = GridManager->GridToWorld(FIntPoint(2, 2)) + FVector(0, 0, Tile * 1.5f);
		const float TodayRad = FMath::DegreesToRadians(TodayWindTowardDegrees);
		const FVector TodayDir(FMath::Cos(TodayRad), FMath::Sin(TodayRad), 0.0f);
		DrawDebugDirectionalArrow(World, Corner, Corner + TodayDir * Tile * 3.0f, Tile, FColor::White, false, -1.0f, 0, 6.0f);
		const FVector SmokeDir(PlumeDir.X, PlumeDir.Y, 0.0f);
		const FVector Low = Corner - FVector(0, 0, Tile * 0.6f);
		DrawDebugDirectionalArrow(World, Low, Low + SmokeDir * Tile * (1.5f + 1.5f * PlumePush), Tile * 0.8f, FColor(150, 120, 90), false, -1.0f, 0, 5.0f);
	}

	for (const TPair<FIntPoint, uint8>& Z : ZoneLayer.Cells)
	{
		if (!(bRoadDrivenGrid && bShowRoadGrid) && CellBuilding.Get(Z.Key) == INDEX_NONE)
		{
			const FColor ZoneColor = Z.Value == static_cast<uint8>(EWindwardZone::Homes) ? FColor(255, 209, 102) : FColor(255, 140, 90);
			DrawDebugBox(World, GridManager->GridToWorld(Z.Key) + FVector(0, 0, 3), FVector(Tile * 0.45f, Tile * 0.45f, 1.0f), ZoneColor, false, -1.0f, 0, 3.0f);
		}
	}
	for (const TPair<FIntPoint, float>& P : PollutionLayer.Cells)
	{
		if (bShowPollutionDots && P.Value >= 10.0f)
		{
			const uint8 A = static_cast<uint8>(FMath::Clamp(P.Value * 2.5f, 0.0f, 255.0f));
			DrawDebugPoint(World, GridManager->GridToWorld(P.Key) + FVector(0, 0, Tile * 1.2f), 4.0f + P.Value * 0.15f, FColor(120, 108, 98, A), false, -1.0f);
		}
	}
}

void AWindwardSimulation::ShowDebugText() const
{
	if (!GEngine)
	{
		return;
	}
	const FWindwardScores Scores = GetScores();
	static const TCHAR* WindNames[] = { TEXT("Calm"), TEXT("Medium"), TEXT("Strong") };
	static const TCHAR* MarketNames[] = { TEXT("Empty"), TEXT("Partly open"), TEXT("Busy") };
	const uint64 KeyBase = 0x57570000ull;
	const FWindwardMetrics& M = Metrics;

	const TArray<FString> Lines = {
		FString::Printf(TEXT("WINDWARD  %02d/%d  %02d:00  %s wind toward %.0f deg (smoke drifts %.0f deg, push %.1f)  %s  x%.0f%s"), M.Month, M.Year, M.Hour, WindNames[static_cast<int32>(M.Wind)],
			M.WindTowardDegrees, M.SmokeDriftDegrees, M.SmokePush, M.bDaylight ? TEXT("day") : TEXT("night"), Speed, IsPaused() ? TEXT(" PAUSED") : TEXT("")),
		FString::Printf(TEXT("Goal 7  Clean Power %.0f%% (target %.0f%%)  blackout months %d  [%.0f]"), M.CleanPowerPercent, CleanPowerTarget, M.BlackoutMonthsInLastYear, Scores.GetGoal(7)),
		FString::Printf(TEXT("Goal 9  Jobs %.0f%% (%d of %d workers, target %.0f%%)  [%.0f]"), M.JobsPercent, M.Employed, M.Workers, JobsTarget, Scores.GetGoal(9)),
		FString::Printf(TEXT("Goal 11 Happiness %.0f (target %.0f)  market %s  people %d  [%.0f]"), M.Happiness, HappinessTarget, MarketNames[static_cast<int32>(M.Market)], M.Population, Scores.GetGoal(11)),
		FString::Printf(TEXT("Goal 13 CO2 %.0f of %.0f t budget  (now %.0f t/yr)  [%.0f]"), M.CO2UsedTonnes, M.CarbonBudgetTonnes, M.CO2RateTonnesPerYear, Scores.GetGoal(13)),
		FString::Printf(TEXT("Power  need %.0f kW = sun+wind %.0f + battery %.0f + coal %.0f + short %.0f + streetlights off %.0f  wasted %.0f"), M.DemandKW, M.SunAndWindKW, M.FromBatteriesKW, M.FromCoalKW, M.ShortfallKW, M.StreetlightsOffKW, M.WastedKW),
		FString::Printf(TEXT("Money  %d coins  (last month %+d)"), M.Money, M.LastMonthNet)
	};
	// Keys are drawn newest-first, so add bottom line first to keep the order readable.
	for (int32 i = Lines.Num() - 1; i >= 0; --i)
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + i, 0.0f, i == 0 ? FColor::White : FColor(180, 220, 255), Lines[i]);
	}
}

// ============================================================ Effects

void AWindwardSimulation::UpdateSmoke(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !GridManager)
	{
		return;
	}
	const float Tile = GridManager->TileSize;

	if (!SmokeISM)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
		auto Make = [&](const TCHAR* Name, const FLinearColor& Color)
		{
			UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, Name);
			ISM->SetupAttachment(RootComponent);
			ISM->SetUsingAbsoluteLocation(true);
			ISM->SetUsingAbsoluteRotation(true);
			ISM->SetUsingAbsoluteScale(true);
			ISM->SetMobility(EComponentMobility::Movable);
			ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ISM->SetCastShadow(false);
			ISM->SetStaticMesh(Sphere);
			ISM->RegisterComponent();
			ISM->SetWorldTransform(FTransform::Identity);
			if (Flat)
			{
				if (UMaterialInstanceDynamic* MID = ISM->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Flat))
				{
					MID->SetVectorParameterValue(TEXT("Color"), Color);
				}
			}
			return ISM;
		};
		SmokeISM = Make(TEXT("ChimneySmoke"), SmokeColor);
		SteamISM = Make(TEXT("CoolingSteam"), SteamColor);
	}

	// Wind pushes the puffs: calm barely, strong a lot.
	const float WindSpeed = TodayWind == EWindwardWind::Calm ? 0.08f : TodayWind == EWindwardWind::Medium ? 0.3f : 0.6f;
	const float WindRad = FMath::DegreesToRadians(TodayWindTowardDegrees);
	const FVector WindVel = FVector(FMath::Cos(WindRad), FMath::Sin(WindRad), 0.0f) * WindSpeed * Tile;

	// Emit. The coal plant smokes in proportion to how much power coal gives right now.
	if (bChimneySmoke && !IsPaused())
	{
		const float CoalMaxKW = [&]()
		{
			float Max = 0.0f;
			for (const FWindwardBuilding& B : Buildings)
			{
				if (B.Data && B.Data->Role == EWindwardRole::CoalPlant && B.IsCoalRunning()) Max += B.Data->MaxOutputKW;
			}
			return Max;
		}();
		// Small towns use a fraction of the plant's capacity: compare to demand so the plume reads clearly.
		const float CoalShare = Metrics.DemandKW > 1.0f ? FMath::Clamp(Metrics.FromCoalKW / Metrics.DemandKW, 0.0f, 1.0f) : 0.0f;
		const float SpeedScale = FMath::Clamp(Speed, 1.0f, 4.0f);

		for (const FWindwardBuilding& B : Buildings)
		{
			AActor* Visual = B.Visual.Get();
			if (!Visual || !B.Data)
			{
				continue;
			}
			float Rate = 0.0f;
			if (B.Data->Role == EWindwardRole::CoalPlant)
			{
				Rate = (B.IsCoalRunning() && CoalMaxKW > 0.0f) ? CoalSmokeRate * CoalShare : 0.0f;
			}
			else if (B.Data->Role == EWindwardRole::Industry)
			{
				Rate = B.bDark ? 0.0f : IndustrySmokeRate;
			}
			if (Rate <= 0.0f)
			{
				continue;
			}
			TArray<USceneComponent*> Comps;
			Visual->GetComponents<USceneComponent>(Comps);
			if (B.Data->Role == EWindwardRole::CoalPlant)
			{
				for (USceneComponent* C : Comps)
				{
					if (UParticleSystemComponent* PSC = Cast<UParticleSystemComponent>(C))
					{
						PSC->SetWorldRotation(FRotator(0.0f, Metrics.SmokeDriftDegrees, 0.0f));
					}
				}
			}
			for (USceneComponent* C : Comps)
			{
				const bool bSmoke = C->ComponentHasTag(WindwardPlaceholderArt::SmokeTag);
				const bool bSteam = C->ComponentHasTag(WindwardPlaceholderArt::SteamTag);
				if (!bSmoke && !bSteam)
				{
					continue;
				}
				if (bSmoke && B.Data->Role == EWindwardRole::CoalPlant)
				{
					continue;
				}
				const float R = (bSteam ? Rate * 0.6f : Rate) * SpeedScale;
				if (FMath::FRand() < R * DeltaTime)
				{
					FSmokePuff P;
					P.bSteam = bSteam;
					P.Pos = C->GetComponentLocation() + FVector(FMath::FRandRange(-0.05f, 0.05f), FMath::FRandRange(-0.05f, 0.05f), 0.0f) * Tile;
					P.Vel = FVector(0.0f, 0.0f, (bSteam ? 0.45f : 0.35f) * Tile) + WindVel * FMath::FRandRange(0.7f, 1.2f);
					P.Life = FMath::FRandRange(3.5f, 5.5f);
					P.Size = (bSteam ? 0.6f : 0.4f) * FMath::FRandRange(0.8f, 1.2f);
					Puffs.Add(P);
				}
			}
		}
	}

	// Move, grow, and shrink away at the end of life.
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		FSmokePuff& P = Puffs[i];
		P.Age += DeltaTime;
		if (P.Age >= P.Life)
		{
			Puffs.RemoveAtSwap(i);
			continue;
		}
		P.Vel = FMath::VInterpTo(P.Vel, FVector(WindVel.X, WindVel.Y, P.Vel.Z * 0.98f), DeltaTime, 0.6f);
		P.Pos += P.Vel * DeltaTime;
	}
	if (Puffs.Num() > 1500)
	{
		Puffs.RemoveAt(0, Puffs.Num() - 1500);
	}

	TArray<FTransform> SmokeXf, SteamXf;
	for (const FSmokePuff& P : Puffs)
	{
		const float T = P.Age / P.Life;
		const float Grow = FMath::Lerp(0.5f, 1.6f, FMath::Min(T * 1.5f, 1.0f));
		const float Fade = T > 0.65f ? 1.0f - (T - 0.65f) / 0.35f : 1.0f;
		const float D = P.Size * Grow * Fade * Tile / 100.0f;
		(P.bSteam ? SteamXf : SmokeXf).Add(FTransform(FRotator::ZeroRotator, P.Pos, FVector(D, D, D * 0.8f)));
	}
	SmokeISM->ClearInstances();
	SteamISM->ClearInstances();
	if (SmokeXf.Num() > 0) SmokeISM->AddInstances(SmokeXf, false, true);
	if (SteamXf.Num() > 0) SteamISM->AddInstances(SteamXf, false, true);
}

void AWindwardSimulation::UpdatePops(float DeltaTime)
{
	for (int32 i = Pops.Num() - 1; i >= 0; --i)
	{
		FBuildPop& Pop = Pops[i];
		AActor* A = Pop.Actor.Get();
		if (!A)
		{
			Pops.RemoveAtSwap(i);
			continue;
		}
		Pop.Time += DeltaTime;
		const float T = FMath::Clamp(Pop.Time / FMath::Max(BuildPopSeconds, 0.01f), 0.0f, 1.0f);
		// Ease out with a little overshoot.
		const float C1 = 1.70158f, C3 = C1 + 1.0f;
		const float E = 1.0f + C3 * FMath::Pow(T - 1.0f, 3.0f) + C1 * FMath::Pow(T - 1.0f, 2.0f);
		const float ZFactor = FMath::Max(0.05f, E);
		A->SetActorScale3D(FVector(Pop.BaseScale.X, Pop.BaseScale.Y, Pop.BaseScale.Z * ZFactor));
		if (T >= 1.0f)
		{
			A->SetActorScale3D(Pop.BaseScale);
			Pops.RemoveAtSwap(i);
		}
	}
}

void AWindwardSimulation::DestroyPowerLineVisual(const FIntPoint& Cell)
{
	if (TWeakObjectPtr<AActor>* Found = PowerLineVisuals.Find(Cell))
	{
		if (AActor* Actor = Found->Get())
		{
			Actor->Destroy();
		}
		PowerLineVisuals.Remove(Cell);
	}
}

void AWindwardSimulation::RefreshPowerLineAndNeighbors(const FIntPoint& Cell)
{
	if (HasPowerLine(Cell) && HasRoad(Cell))
	{
		SpawnPowerLineVisual(Cell);
	}
	else
	{
		DestroyPowerLineVisual(Cell);
	}
	for (const FIntPoint& D : GDirs)
	{
		const FIntPoint N = Cell + D;
		if (HasPowerLine(N) && HasRoad(N))
		{
			SpawnPowerLineVisual(N);
		}
	}
}

void AWindwardSimulation::SpawnPowerLineVisual(const FIntPoint& Cell)
{
	UWorld* World = GetWorld();
	if (!World || !GridManager || !HasPowerLine(Cell) || !HasRoad(Cell))
	{
		return;
	}
	DestroyPowerLineVisual(Cell);

	const float Tile = GridManager->TileSize;
	const float PoleHeight = 0.85f * Tile;

	auto GetPoleBaseAndPerp = [&](const FIntPoint& C, FVector& OutBase, FIntPoint& OutPerp)
	{
		const bool bRoadX = HasRoad(C + FIntPoint(1, 0)) || HasRoad(C - FIntPoint(1, 0));
		const bool bRoadY = HasRoad(C + FIntPoint(0, 1)) || HasRoad(C - FIntPoint(0, 1));
		const FIntPoint Perp = (bRoadY && !bRoadX) ? FIntPoint(1, 0) : FIntPoint(0, 1);
		OutPerp = Perp;
		FIntPoint Side = Perp;
		if (CellBuilding.Get(C + Perp) != INDEX_NONE)
		{
			Side = Perp;
		}
		else if (CellBuilding.Get(C - Perp) != INDEX_NONE)
		{
			Side = FIntPoint(-Perp.X, -Perp.Y);
		}
		OutBase = GridManager->GridToWorld(C) + FVector(Side.X, Side.Y, 0.0f) * (0.42f * Tile);
	};

	FVector PoleBase = FVector::ZeroVector;
	FIntPoint PerpAxis = FIntPoint(0, 1);
	GetPoleBaseAndPerp(Cell, PoleBase, PerpAxis);
	const FVector PoleTop = PoleBase + FVector(0.0f, 0.0f, PoleHeight);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FRotator::ZeroRotator, PoleBase), Params);
	if (!Actor)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Actor->AddInstanceComponent(Root);

	UMaterialInterface* FlatMat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
	if (!FlatMat)
	{
		FlatMat = LoadObject<UMaterialInterface>(nullptr, GBasicShapeMaterialPath);
	}
	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, GCubePath);
	UStaticMesh* CylMesh = LoadObject<UStaticMesh>(nullptr, GCylinderPath);

	// 1. Roadside utility pole
	if (UStaticMeshComponent* PoleComp = NewObject<UStaticMeshComponent>(Actor, TEXT("Pole")))
	{
		PoleComp->SetupAttachment(Root);
		PoleComp->SetMobility(EComponentMobility::Movable);
		PoleComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PoleComp->SetCastShadow(false);
		if (CylMesh)
		{
			PoleComp->SetStaticMesh(CylMesh);
			const float RadiusScale = (0.05f * Tile) / 100.0f;
			PoleComp->SetRelativeScale3D(FVector(RadiusScale, RadiusScale, PoleHeight / 100.0f));
			PoleComp->SetRelativeLocation(FVector(0.0f, 0.0f, PoleHeight * 0.5f));
			if (FlatMat)
			{
				if (UMaterialInstanceDynamic* MID = PoleComp->CreateAndSetMaterialInstanceDynamicFromMaterial(0, FlatMat))
				{
					MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.14f, 0.10f, 1.0f));
				}
			}
		}
		PoleComp->RegisterComponent();
		Actor->AddInstanceComponent(PoleComp);
	}

	auto AddWire = [&](const FVector& WorldA, const FVector& WorldB, const TCHAR* CompName)
	{
		if (!CubeMesh) return;
		const FVector Delta = WorldB - WorldA;
		const float Dist = Delta.Size();
		if (Dist < 1.0f) return;
		if (UStaticMeshComponent* Wire = NewObject<UStaticMeshComponent>(Actor, CompName))
		{
			Wire->SetupAttachment(Root);
			Wire->SetMobility(EComponentMobility::Movable);
			Wire->SetStaticMesh(CubeMesh);
			Wire->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Wire->SetCastShadow(false);
			Wire->SetWorldLocation((WorldA + WorldB) * 0.5f);
			Wire->SetWorldRotation(Delta.Rotation());
			const float Thick = (0.012f * Tile) / 100.0f;
			Wire->SetWorldScale3D(FVector(Dist / 100.0f, Thick, Thick));
			if (FlatMat)
			{
				if (UMaterialInstanceDynamic* MID = Wire->CreateAndSetMaterialInstanceDynamicFromMaterial(0, FlatMat))
				{
					MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.08f, 0.08f, 0.09f, 1.0f));
				}
			}
			Wire->RegisterComponent();
			Actor->AddInstanceComponent(Wire);
		}
	};

	// 2. Overhead wire segments to adjacent +X and +Y roadside poles along the road
	const FIntPoint WireDirs[2] = { FIntPoint(1, 0), FIntPoint(0, 1) };
	for (int32 i = 0; i < 2; ++i)
	{
		const FIntPoint N = Cell + WireDirs[i];
		if (HasPowerLine(N) && HasRoad(N))
		{
			FVector NBase = FVector::ZeroVector;
			FIntPoint NPerp = FIntPoint::ZeroValue;
			GetPoleBaseAndPerp(N, NBase, NPerp);
			AddWire(PoleTop, NBase + FVector(0.0f, 0.0f, PoleHeight), i == 0 ? TEXT("WireX") : TEXT("WireY"));
		}
	}

	// 3. Service-drop wires to adjacent buildings on the left or right of this road cell
	const FIntPoint Sides[2] = { PerpAxis, FIntPoint(-PerpAxis.X, -PerpAxis.Y) };
	for (int32 i = 0; i < 2; ++i)
	{
		const FIntPoint Adj = Cell + Sides[i];
		if (CellBuilding.Get(Adj) != INDEX_NONE)
		{
			const FVector BuildingDrop = GridManager->GridToWorld(Adj) + FVector(0.0f, 0.0f, PoleHeight * 0.55f);
			AddWire(PoleTop, BuildingDrop, i == 0 ? TEXT("ServiceDropA") : TEXT("ServiceDropB"));
		}
	}

#if WITH_EDITOR
	Actor->SetActorLabel(FString::Printf(TEXT("WW_PowerLine_%d_%d"), Cell.X, Cell.Y));
#endif
	PowerLineVisuals.Add(Cell, Actor);
}

void AWindwardSimulation::UpdateDayNightAndFog(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!CachedSunLight.IsValid())
	{
		CachedSunLight = Cast<ADirectionalLight>(UGameplayStatics::GetActorOfClass(World, ADirectionalLight::StaticClass()));
		if (CachedSunLight.IsValid())
		{
			if (USceneComponent* Root = CachedSunLight->GetRootComponent())
			{
				Root->SetMobility(EComponentMobility::Movable);
			}
		}
	}

	if (!CachedHeightFog.IsValid())
	{
		CachedHeightFog = Cast<AExponentialHeightFog>(UGameplayStatics::GetActorOfClass(World, AExponentialHeightFog::StaticClass()));
	}

	if (ADirectionalLight* Sun = CachedSunLight.Get())
	{
		float TargetPitch = -35.0f;
		FLinearColor TargetColor(0.32f, 0.48f, 0.95f);
		float TargetIntensity = 1.1f;

		// Fast-forward: a day passes in a few seconds or less, so hold the midday look instead of flashing.
		const float H = Speed >= HoldSunAtSpeed ? HeldSunHour : ExactHourOfDay;
		if (H >= 6.0f && H < 10.0f)
		{
			const float Alpha = (H - 6.0f) / 4.0f;
			TargetPitch = FMath::Lerp(-6.0f, -38.0f, Alpha);
			TargetColor = FLinearColor(1.0f, 0.76f, 0.48f);
			TargetIntensity = FMath::Lerp(2.5f, 7.0f, Alpha);
		}
		else if (H >= 10.0f && H < 15.0f)
		{
			const float Alpha = (H - 10.0f) / 5.0f;
			TargetPitch = FMath::Lerp(-38.0f, -68.0f, Alpha);
			TargetColor = FLinearColor(1.0f, 0.98f, 0.94f);
			TargetIntensity = 8.5f;
		}
		else if (H >= 15.0f && H < 18.5f)
		{
			const float Alpha = (H - 15.0f) / 3.5f;
			TargetPitch = FMath::Lerp(-68.0f, -4.0f, Alpha);
			TargetColor = FLinearColor(1.0f, 0.56f, 0.28f);
			TargetIntensity = FMath::Lerp(7.0f, 2.0f, Alpha);
		}

		const FRotator CurRot = Sun->GetActorRotation();
		const FRotator TargetRot(TargetPitch, CurRot.Yaw, CurRot.Roll);
		Sun->SetActorRotation(FMath::RInterpTo(CurRot, TargetRot, DeltaTime, 2.0f));

		if (ULightComponent* LightComp = Sun->GetLightComponent())
		{
			LightComp->SetLightColor(FMath::CInterpTo(LightComp->GetLightColor(), TargetColor, DeltaTime, 2.0f));
			LightComp->SetIntensity(FMath::FInterpTo(LightComp->Intensity, TargetIntensity, DeltaTime, 2.0f));
		}
	}

	if (AExponentialHeightFog* Fog = CachedHeightFog.Get())
	{
		if (UExponentialHeightFogComponent* FogComp = Fog->GetComponent())
		{
			bool bCoalOpen = false;
			for (const FWindwardBuilding& B : Buildings)
			{
				if (B.Data && B.Data->Role == EWindwardRole::CoalPlant && B.IsCoalRunning())
				{
					bCoalOpen = true;
					break;
				}
			}
			const float TargetDensity = bCoalOpen ? 0.042f : 0.002f;
			const FLinearColor TargetFogColor = bCoalOpen ? FLinearColor(0.32f, 0.25f, 0.19f) : FLinearColor(0.45f, 0.68f, 0.95f);
			FogComp->SetFogDensity(FMath::FInterpTo(FogComp->FogDensity, TargetDensity, DeltaTime, 1.5f));
			FogComp->SetFogInscatteringColor(FMath::CInterpTo(FogComp->FogInscatteringLuminance, TargetFogColor, DeltaTime, 1.5f));
		}
	}
}

void AWindwardSimulation::ResetToStartingTown()
{
	StartNewGame();
	OnGameReset.Broadcast();
}

void AWindwardSimulation::UpdateTurbineSpin()
{
	const int32 WindNow = static_cast<int32>(TodayWind) + (IsPaused() ? 10 : 0);
	if (!bTurbinesFollowWind || WindNow == LastSpinWind)
	{
		return;
	}
	LastSpinWind = WindNow;
	const float Factor = IsPaused() ? 0.0f : TodayWind == EWindwardWind::Calm ? 0.3f : TodayWind == EWindwardWind::Medium ? 1.0f : 1.9f;
	for (const FWindwardBuilding& B : Buildings)
	{
		AActor* Visual = B.Visual.Get();
		if (!Visual || !B.Data || B.Data->Role != EWindwardRole::Wind)
		{
			continue;
		}
		if (URotatingMovementComponent* Spin = Visual->FindComponentByClass<URotatingMovementComponent>())
		{
			const float Base = B.Data->Footprint.X >= 2 ? 70.0f : 140.0f;
			Spin->RotationRate = FRotator(0.0f, 0.0f, Base * Factor);
		}
	}
}

// ============================================================ Overlays

void AWindwardSimulation::SetOverlay(EWindwardOverlay InOverlay)
{
	Overlay = InOverlay;
	OverlayRefreshTimer = 0.0f;
	bRoadGridDirty = true;   // the road grid hides under ground overlays
	RefreshOverlay();
}

FLinearColor AWindwardSimulation::GetOverlayColor(const FWindwardBuilding& B) const
{
	const FLinearColor Neutral(0.32f, 0.32f, 0.33f);
	if (!B.Data)
	{
		return Neutral;
	}
	if (Overlay == EWindwardOverlay::Power)
	{
		const EWindwardRole R = B.Data->Role;
		if (R == EWindwardRole::Solar || R == EWindwardRole::Wind || R == EWindwardRole::Battery)
		{
			return FLinearColor(0.15f, 0.55f, 1.0f);      // clean source
		}
		if (R == EWindwardRole::CoalPlant)
		{
			return B.IsCoalRunning() ? FLinearColor(0.35f, 0.22f, 0.15f) : GetBatteryCapacityKWh(B) > 0.0f ? FLinearColor(0.15f, 0.55f, 1.0f) : Neutral;
		}
		if (PowerUse(B) <= 0.0f)
		{
			return Neutral;
		}
		if (B.bDark)
		{
			return FLinearColor(0.9f, 0.08f, 0.06f);     // blackout
		}
		if (!B.bConnectedToPower)
		{
			return FLinearColor(0.95f, 0.45f, 0.05f);    // not connected
		}
		return B.bRooftopSolar ? FLinearColor(0.2f, 0.85f, 0.85f) : FLinearColor(0.2f, 0.8f, 0.25f);
	}
	if (Overlay == EWindwardOverlay::Happiness)
	{
		if (B.Data->Role != EWindwardRole::Home)
		{
			return Neutral;
		}
		if (!B.bLivedIn)
		{
			return FLinearColor(0.12f, 0.12f, 0.12f);
		}
		const float H = FMath::Clamp(B.Happiness / 100.0f, 0.0f, 1.0f);
		return H < 0.5f ? FMath::Lerp(FLinearColor(0.9f, 0.1f, 0.08f), FLinearColor(0.95f, 0.8f, 0.1f), H * 2.0f)
			: FMath::Lerp(FLinearColor(0.95f, 0.8f, 0.1f), FLinearColor(0.15f, 0.8f, 0.25f), (H - 0.5f) * 2.0f);
	}
	return B.Data->GetCategoryColor();
}

void AWindwardSimulation::RefreshOverlay()
{
	for (const FWindwardBuilding& B : Buildings)
	{
		UpdateVisual(B);
	}

	if (!GridManager || !GetWorld())
	{
		return;
	}
	// Ground tiles in five colour steps (one instanced mesh per step).
	static const FLinearColor PollutionSteps[5] = {
		FLinearColor(0.55f, 0.50f, 0.20f), FLinearColor(0.55f, 0.35f, 0.10f), FLinearColor(0.45f, 0.20f, 0.06f), FLinearColor(0.30f, 0.10f, 0.05f), FLinearColor(0.15f, 0.04f, 0.04f) };
	static const FLinearColor NoiseSteps[5] = {
		FLinearColor(0.35f, 0.45f, 0.75f), FLinearColor(0.45f, 0.30f, 0.75f), FLinearColor(0.60f, 0.20f, 0.70f), FLinearColor(0.75f, 0.12f, 0.55f), FLinearColor(0.85f, 0.05f, 0.35f) };
	if (OverlayISMs.Num() == 0)
	{
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, GPlanePath);
		// The District view uses one mesh per district instead, and the last one for the outline of Riverside.
		for (int32 i = 0; i < FMath::Max(5, Districts.Num()) + 1; ++i)
		{
			UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Overlay%d"), i));
			ISM->SetupAttachment(RootComponent);
			ISM->SetUsingAbsoluteLocation(true);
			ISM->SetUsingAbsoluteRotation(true);
			ISM->SetUsingAbsoluteScale(true);
			ISM->SetMobility(EComponentMobility::Movable);
			ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ISM->SetCastShadow(false);
			ISM->SetStaticMesh(Plane);
			ISM->RegisterComponent();
			ISM->SetWorldTransform(FTransform::Identity);
			OverlayISMs.Add(ISM);
		}
	}
	const bool bPollution = Overlay == EWindwardOverlay::Pollution;
	const bool bNoise = Overlay == EWindwardOverlay::Noise;
	const bool bDistricts = Overlay == EWindwardOverlay::Districts;
	UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
	for (int32 i = 0; i < OverlayISMs.Num(); ++i)
	{
		OverlayISMs[i]->ClearInstances();
		if ((bPollution || bNoise || bDistricts) && Flat)
		{
			UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(OverlayISMs[i]->GetMaterial(0));
			if (!MID)
			{
				MID = OverlayISMs[i]->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Flat);
			}
			if (MID)
			{
				MID->SetVectorParameterValue(TEXT("Color"), bDistricts ? (Districts.IsValidIndex(i) ? Districts[i].Color : i == OverlayISMs.Num() - 1 ? RiversideColor : FLinearColor::Black)
					: i >= 5 ? FLinearColor::Black : bPollution ? PollutionSteps[i] : NoiseSteps[i]);
			}
		}
	}
	if (!bPollution && !bNoise && !bDistricts)
	{
		return;
	}

	const float Tile = GridManager->TileSize;
	const FVector Scale(Tile * 0.98f / 100.0f, Tile * 0.98f / 100.0f, 1.0f);
	if (bDistricts)
	{
		TArray<TArray<FTransform>> Tiles;
		Tiles.SetNum(OverlayISMs.Num());
		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				const int32 District = GetDistrictAt(FIntPoint(X, Y));
				if (Tiles.IsValidIndex(District))
				{
					Tiles[District].Emplace(FRotator::ZeroRotator, GridManager->GridToWorld(FIntPoint(X, Y)) + FVector(0, 0, 4.0f), Scale);
				}
			}
		}
		for (int32 i = 0; i < Tiles.Num(); ++i)
		{
			OverlayISMs[i]->AddInstances(Tiles[i], false, true);
		}
		// Riverside: a strip along each side, a little above the tiles.
		const FVector Low = GridManager->GridToWorld(RiversideMinCell) + FVector(-0.5f * Tile, -0.5f * Tile, 8.0f);
		const FVector High = GridManager->GridToWorld(RiversideMaxCell) + FVector(0.5f * Tile, 0.5f * Tile, 8.0f);
		const FVector Middle = (Low + High) * 0.5f;
		const float Strip = 0.2f * Tile;
		const FVector AlongX((High.X - Low.X + Strip) / 100.0f, Strip / 100.0f, 1.0f);
		const FVector AlongY(Strip / 100.0f, (High.Y - Low.Y + Strip) / 100.0f, 1.0f);
		OverlayISMs.Last()->AddInstances({
			FTransform(FRotator::ZeroRotator, FVector(Middle.X, Low.Y, Low.Z), AlongX), FTransform(FRotator::ZeroRotator, FVector(Middle.X, High.Y, Low.Z), AlongX),
			FTransform(FRotator::ZeroRotator, FVector(Low.X, Middle.Y, Low.Z), AlongY), FTransform(FRotator::ZeroRotator, FVector(High.X, Middle.Y, Low.Z), AlongY) }, false, true);
		return;
	}
	auto AddCell = [&](const FIntPoint& C, float Value, float Full)
	{
		const int32 Step = FMath::Clamp(static_cast<int32>(Value / Full * 5.0f), 0, 4);
		OverlayISMs[Step]->AddInstance(FTransform(FRotator::ZeroRotator, GridManager->GridToWorld(C) + FVector(0, 0, 4.0f), Scale), true);
	};
	if (bPollution)
	{
		for (const TPair<FIntPoint, float>& P : PollutionLayer.Cells)
		{
			if (P.Value >= 3.0f) AddCell(P.Key, P.Value, 60.0f);
		}
	}
	else
	{
		for (const TPair<FIntPoint, int32>& N : NoiseLayer.Cells)
		{
			if (N.Value >= 2) AddCell(N.Key, static_cast<float>(N.Value), 20.0f);
		}
	}
}

void AWindwardSimulation::UpdateRooftopSolarVisual(const FWindwardBuilding& B)
{
	AActor* Actor = B.Visual.Get();
	if (!Actor || !B.bRooftopSolar || !GridManager)
	{
		return;
	}
	static const FName RoofSolarTag(TEXT("RoofSolar"));
	TArray<UStaticMeshComponent*> Parts;
	Actor->GetComponents<UStaticMeshComponent>(Parts);
	float TopZ = Actor->GetActorLocation().Z;
	for (UStaticMeshComponent* P : Parts)
	{
		if (P->ComponentHasTag(RoofSolarTag))
		{
			return;   // already there
		}
		if (P->ComponentHasTag(WindwardPlaceholderArt::BodyTag))
		{
			TopZ = FMath::Max(TopZ, P->Bounds.GetBox().Max.Z);
		}
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, GCubePath);
	UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, GSolidMaterialPath);
	if (!Cube)
	{
		return;
	}
	const float Tile = GridManager->TileSize;
	const bool bFlatRoof = B.Size.X * B.Size.Y >= 4;
	// Houses: on the road-facing roof slope. Flat blocks: a row of tilted panels on the roof.
	const int32 Count = bFlatRoof ? 3 : 1;
	for (int32 i = 0; i < Count; ++i)
	{
		UStaticMeshComponent* Panel = NewObject<UStaticMeshComponent>(Actor);
		Panel->SetupAttachment(Actor->GetRootComponent());
		Panel->SetMobility(EComponentMobility::Movable);
		Panel->SetStaticMesh(Cube);
		Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Panel->ComponentTags.Add(RoofSolarTag);
		Panel->ComponentTags.Add(FName(*FString::Printf(TEXT("WWColor_%08X"), FLinearColor::FromSRGBColor(FColor(0x22, 0x44, 0xA8)).ToFColor(false).ToPackedARGB())));
		const float LocalTop = (TopZ - Actor->GetActorLocation().Z) / Tile;
		if (bFlatRoof)
		{
			Panel->SetRelativeLocation(FVector(0.0f, (i - 1) * 0.45f, LocalTop + 0.12f) * Tile);
			Panel->SetRelativeRotation(FRotator(-25.0f, 0.0f, 0.0f));
			Panel->SetRelativeScale3D(FVector(0.55f, 0.38f, 0.03f) * Tile / 100.0f);
		}
		else
		{
			Panel->SetRelativeLocation(FVector(0.2f, 0.0f, LocalTop + 0.17f) * Tile);
			Panel->SetRelativeRotation(FRotator(-45.0f, 0.0f, 0.0f));
			Panel->SetRelativeScale3D(FVector(0.38f, 0.55f, 0.025f) * Tile / 100.0f);
		}
		Panel->RegisterComponent();
		Actor->AddInstanceComponent(Panel);
		if (Flat)
		{
			if (UMaterialInstanceDynamic* MID = Panel->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Flat))
			{
				MID->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor(0x22, 0x44, 0xA8)));
			}
		}
	}
}

// ============================================================ Construction and milestones

void AWindwardSimulation::GetRoadCells(TArray<FIntPoint>& OutCells) const
{
	OutCells.Reset();
	for (const TPair<FIntPoint, uint8>& R : RoadLayer.Cells)
	{
		if (R.Value)
		{
			OutCells.Add(R.Key);
		}
	}
}

void AWindwardSimulation::UpdateConstruction()
{
	if (AreDefencesBought() && TotalHours == DefencesReadyAtHour)
	{
		Say(TEXT("Engineer"), *FString::Printf(TEXT("The flood defences in %s are finished."), *RiversideName.ToString()), NAME_None);
	}
	for (FWindwardBuilding& B : Buildings)
	{
		if (B.IsBuilt())
		{
			continue;
		}
		if (B.IsWaitingToStart())
		{
			// First the consultation (StepConsultations), then a protest if there is one, then residents raise their part.
			if (!B.bInConsultation)
			{
				--(B.ProtestHoursLeft > 0 ? B.ProtestHoursLeft : B.RaisingHoursLeft);
				if (!B.IsWaitingToStart())
				{
					StartBuilding(B);
				}
			}
			continue;
		}
		// Count whole hours, so rounding errors cannot add an extra hour to a long build.
		const float HoursDone = FMath::RoundToFloat(B.BuildProgress * B.BuildHours) + 1.0f;
		B.BuildProgress = FMath::Min(1.0f, HoursDone / FMath::Max(1.0f, B.BuildHours));
		if (AActor* Visual = B.Visual.Get())
		{
			Visual->SetActorScale3D(FVector(1.0f, 1.0f, FMath::Max(0.05f, B.BuildProgress * 0.85f)));
		}
		if (B.IsBuilt())
		{
			// Open for business: switch on, then a little pop.
			B.FinishedAtHour = TotalHours;
			UpdateVisual(B);
			bNetworkDirty = true;
			bEnvironmentDirty = true;
			LastSpinWind = -1;
			if (AActor* Visual = B.Visual.Get())
			{
				Pops.Add({ Visual, BuildPopSeconds * 0.4f });
			}
		}
	}
}

namespace
{
	/** Place of "Close the coal plant" in GMilestones. */
	constexpr int32 GCloseCoalMilestone = 8;
}

float AWindwardSimulation::MilestoneValue(int32 Index, float& Target) const
{
	auto Count = [&](TFunctionRef<bool(const FWindwardBuilding&)> Pred)
	{
		int32 N = 0;
		for (const FWindwardBuilding& B : Buildings)
		{
			N += (B.Data && B.IsBuilt() && Pred(B)) ? 1 : 0;
		}
		return static_cast<float>(N);
	};
	switch (Index)
	{
	case 0: Target = 1; return Count([](const FWindwardBuilding& B) { return B.bPlayerBuilt && B.Data->Role == EWindwardRole::Wind; });
	case 1: Target = 2; return Count([](const FWindwardBuilding& B) { return B.bPlayerBuilt && B.Data->Role == EWindwardRole::Park; });
	case 2: Target = 3; return Count([](const FWindwardBuilding& B) { return B.bRooftopSolar; });
	case 3: Target = 25; return MilestoneCleanPercent();
	case 4: Target = 5; return Count([](const FWindwardBuilding& B) { return B.bInsulated; });
	case 5: Target = 1; return Count([](const FWindwardBuilding& B) { return B.Data->Role == EWindwardRole::Battery; });
	case 6: Target = 250; return static_cast<float>(Metrics.Population);
	case 7: Target = CleanMilestoneTarget; return MilestoneCleanPercent();
	case GCloseCoalMilestone: Target = 1; return IsCoalClosedByTown() ? 1.0f : 0.0f;
	case 9:
	{
		const FWindwardScores Scores = GetScores();
		Target = QuotientMilestoneTarget;
		return Scores.Month >= QuotientMilestoneFromMonth ? Scores.Quotient : 0.0f;
	}
	default: Target = 1; return 0;
	}
}

namespace
{
	/** {0} in a title is replaced by the target. */
	struct FMilestoneText
	{
		const TCHAR* Title;
		const TCHAR* Hint;
		const TCHAR* Unit;
		FString GetTitle(float Target) const { return FString(Title).Replace(TEXT("{0}"), *FString::SanitizeFloat(Target, 0)); }
	};
	const FMilestoneText GMilestones[] = {
		{ TEXT("Build your first wind turbine"), TEXT("SDG 7: pick a turbine in Build and place it beside a road."), TEXT("") },
		{ TEXT("Plant two parks"), TEXT("SDG 11: parks lift happiness and soak up smoke."), TEXT("") },
		{ TEXT("Fit rooftop solar on 3 homes"), TEXT("SDG 7: Select tool, click a home, Add rooftop solar."), TEXT("") },
		{ TEXT("Reach {0}% clean power"), TEXT("SDG 7: more turbines and solar. Watch the power card."), TEXT("%") },
		{ TEXT("Insulate 5 homes"), TEXT("SDG 7 + 11: insulated homes use less power and are happier."), TEXT("") },
		{ TEXT("Build a community battery"), TEXT("SDG 7: store spare sun and wind for the night."), TEXT("") },
		{ TEXT("Grow to 250 people"), TEXT("SDG 11: zone homes along roads and keep people happy."), TEXT(" people") },
		{ TEXT("Reach {0}% clean power"), TEXT("SDG 7: enough clean power to carry the town most hours."), TEXT("%") },
		{ TEXT("Close the coal plant"), TEXT("SDG 13: Select tool, click the coal plant, announce it, then close it."), TEXT("") },
		{ TEXT("Quotient of {0} or more"), TEXT("All four SDGs together. Press G to see what holds a score back. Counts after the first year."), TEXT("") },
	};
}

void AWindwardSimulation::CheckMilestones()
{
	const int32 Total = UE_ARRAY_COUNT(GMilestones);
	while (MilestoneIndex < Total)
	{
		float Target = 1.0f;
		const float Value = MilestoneValue(MilestoneIndex, Target);
		if (Value < Target)
		{
			if (MilestoneIndex == GCloseCoalMilestone && Buildings.ContainsByPredicate([](const FWindwardBuilding& B) { return B.bForcedClosed; }))
			{
				// The player can no longer close it, so do not leave the tracker stuck here.
				Say(TEXT("Milestone missed"), bClimateEmergency ? TEXT("the climate emergency closed the plant for you") : TEXT("the plant was closed for you"), NAME_None);
				++MilestoneIndex;
				continue;
			}
			return;
		}
		const FMilestoneText& M = GMilestones[MilestoneIndex];
		Say(TEXT("Milestone reached"), *M.GetTitle(Target), NAME_None);
		++MilestoneIndex;
	}
}

bool AWindwardSimulation::GetCurrentMilestone(FText& Title, FText& Hint, float& Progress, FString& ProgressText, int32& Index, int32& Total) const
{
	Total = UE_ARRAY_COUNT(GMilestones);
	Index = MilestoneIndex;
	if (MilestoneIndex >= Total)
	{
		return false;
	}
	const FMilestoneText& M = GMilestones[MilestoneIndex];
	float Target = 1.0f;
	const float Value = MilestoneValue(MilestoneIndex, Target);
	Title = FText::FromString(M.GetTitle(Target));
	Hint = FText::FromString(M.Hint);
	Progress = Target > 0.0f ? FMath::Clamp(Value / Target, 0.0f, 1.0f) : 0.0f;
	ProgressText = FString::Printf(TEXT("%.0f / %.0f%s"), FMath::Min(Value, Target), Target, M.Unit);
	return true;
}

#undef LOCTEXT_NAMESPACE
