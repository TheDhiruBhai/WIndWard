#include "WindwardPlaceholderArt.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "WindwardBuildingData.h"

namespace WindwardPlaceholderArt
{
	const FName BodyTag(TEXT("Body"));
	const FName SmokeTag(TEXT("SmokeEmitter"));
	const FName SteamTag(TEXT("SteamEmitter"));
	const FString ColorTagPrefix(TEXT("WWColor_"));

	bool GetBodyColor(const UActorComponent* Component, FLinearColor& OutColor)
	{
		for (const FName& Tag : Component->ComponentTags)
		{
			const FString S = Tag.ToString();
			if (S.StartsWith(ColorTagPrefix))
			{
				const uint32 Packed = FParse::HexNumber(*S.Mid(ColorTagPrefix.Len()));
				FColor C;
				C.A = (Packed >> 24) & 0xFF; C.R = (Packed >> 16) & 0xFF; C.G = (Packed >> 8) & 0xFF; C.B = Packed & 0xFF;
				OutColor = FLinearColor(C.R / 255.0f, C.G / 255.0f, C.B / 255.0f, 1.0f);
				return true;
			}
		}
		return false;
	}

	namespace
	{
		FLinearColor Srgb(uint8 R, uint8 G, uint8 B) { return FLinearColor::FromSRGBColor(FColor(R, G, B)); }
		FLinearColor Shade(const FLinearColor& C, float F) { return FLinearColor(C.R * F, C.G * F, C.B * F, 1.0f); }

		const FLinearColor Concrete = Srgb(0xB8, 0xB4, 0xAC);
		const FLinearColor DarkConcrete = Srgb(0x7A, 0x77, 0x72);
		const FLinearColor Glass = Srgb(0x2A, 0x3A, 0x4A);
		const FLinearColor Trunk = Srgb(0x6B, 0x4A, 0x2F);
		const FLinearColor Leaf = Srgb(0x3F, 0x9A, 0x3C);
		const FLinearColor White = Srgb(0xF2, 0xF2, 0xEE);

		/**
		 * Adds parts in tile units: X forward (front edge at +L/2), Y across, Z up from the ground.
		 * Every part is one basic-shape mesh with its own colour.
		 */
		struct FBuilder
		{
			AActor* Actor = nullptr;
			USceneComponent* Root = nullptr;
			UMaterialInterface* Mat = nullptr;
			float T = 200.0f;
			UStaticMesh* CubeMesh = nullptr;
			UStaticMesh* CylinderMesh = nullptr;
			UStaticMesh* ConeMesh = nullptr;
			UStaticMesh* SphereMesh = nullptr;

			UStaticMeshComponent* Part(UStaticMesh* Mesh, const FVector& Center, const FVector& Size, const FLinearColor& Color,
				const FRotator& Rot = FRotator::ZeroRotator, USceneComponent* Parent = nullptr, bool bBody = false)
			{
				if (!Mesh)
				{
					return nullptr;
				}
				UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Actor);
				C->SetupAttachment(Parent ? Parent : Root);
				C->SetMobility(EComponentMobility::Movable);
				C->SetStaticMesh(Mesh);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetRelativeLocation(Center * T);
				C->SetRelativeRotation(Rot);
				C->SetRelativeScale3D(Size * T / 100.0f);
				if (bBody)
				{
					C->ComponentTags.Add(BodyTag);
				}
				// Every part remembers its colour, so info views can recolour the model and put it back.
				C->ComponentTags.Add(FName(*FString::Printf(TEXT("%s%08X"), *ColorTagPrefix, Color.ToFColor(false).ToPackedARGB())));
				C->RegisterComponent();
				Actor->AddInstanceComponent(C);
				if (Mat)
				{
					if (UMaterialInstanceDynamic* MID = C->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Mat))
					{
						MID->SetVectorParameterValue(TEXT("Color"), Color);
					}
				}
				return C;
			}

			/** Box resting on Z (bottom at Z). */
			UStaticMeshComponent* Box(float X, float Y, float Z, float SX, float SY, float SZ, const FLinearColor& C, bool bBody = false, const FRotator& Rot = FRotator::ZeroRotator)
			{
				return Part(CubeMesh, FVector(X, Y, Z + SZ * 0.5f), FVector(SX, SY, SZ), C, Rot, nullptr, bBody);
			}
			UStaticMeshComponent* Cyl(float X, float Y, float Z, float D, float H, const FLinearColor& C, bool bBody = false)
			{
				return Part(CylinderMesh, FVector(X, Y, Z + H * 0.5f), FVector(D, D, H), C, FRotator::ZeroRotator, nullptr, bBody);
			}
			UStaticMeshComponent* Cone(float X, float Y, float Z, float D, float H, const FLinearColor& C)
			{
				return Part(ConeMesh, FVector(X, Y, Z + H * 0.5f), FVector(D, D, H), C);
			}
			UStaticMeshComponent* Ball(float X, float Y, float Z, float D, float H, const FLinearColor& C)
			{
				return Part(SphereMesh, FVector(X, Y, Z + H * 0.5f), FVector(D, D, H), C);
			}
			/** Gable roof: a box turned 45 degrees on its ridge (ridge along Y), sunk halfway into the walls below. */
			void GableRoof(float X, float Y, float TopOfWalls, float Depth, float Width, const FLinearColor& C)
			{
				const float Side = Depth / FMath::Sqrt(2.0f);
				Part(CubeMesh, FVector(X, Y, TopOfWalls), FVector(Side, Width, Side), C, FRotator(45.0f, 0.0f, 0.0f));
			}
			/** Invisible point the simulation emits smoke or steam from. */
			void Marker(const FName& Tag, float X, float Y, float Z)
			{
				USceneComponent* M = NewObject<USceneComponent>(Actor);
				M->SetupAttachment(Root);
				M->SetMobility(EComponentMobility::Movable);
				M->SetRelativeLocation(FVector(X, Y, Z) * T);
				M->ComponentTags.Add(Tag);
				M->RegisterComponent();
				Actor->AddInstanceComponent(M);
			}
			void Tree(float X, float Y, float Scale, FRandomStream& Rand)
			{
				Cyl(X, Y, 0.0f, 0.06f * Scale, 0.25f * Scale, Trunk);
				const FLinearColor L = Shade(Leaf, Rand.FRandRange(0.8f, 1.15f));
				if (Rand.FRand() < 0.5f)
				{
					Ball(X, Y, 0.18f * Scale, 0.34f * Scale, 0.38f * Scale, L);
				}
				else
				{
					Cone(X, Y, 0.15f * Scale, 0.34f * Scale, 0.55f * Scale, L);
				}
			}
		};

		void BuildHouse(FBuilder& B, const FLinearColor& Body, FRandomStream& Rand)
		{
			static const FLinearColor Roofs[] = { Srgb(0x8E, 0x3B, 0x2E), Srgb(0x5A, 0x4E, 0x6E), Srgb(0x3E, 0x5C, 0x4A), Srgb(0x6E, 0x4A, 0x32) };
			const float H = Rand.FRandRange(0.38f, 0.5f);
			B.Box(0, 0, 0, 0.72f, 0.72f, H, Body, true);
			B.GableRoof(0, 0, H, 0.8f, 0.8f, Roofs[Rand.RandRange(0, 3)]);
			B.Box(0.36f, 0.0f, 0.0f, 0.02f, 0.14f, 0.22f, Shade(Body, 0.45f));                   // door
			B.Box(0.36f, 0.2f, 0.2f, 0.02f, 0.12f, 0.1f, Glass);                                    // windows
			B.Box(0.36f, -0.2f, 0.2f, 0.02f, 0.12f, 0.1f, Glass);
			B.Box(-0.15f, 0.22f, H, 0.1f, 0.1f, 0.35f, DarkConcrete);                               // chimney
		}

		void BuildFlats(FBuilder& B, float L, float W, const FLinearColor& Body)
		{
			const float H = 1.3f;
			B.Box(0, 0, 0, L * 0.82f, W * 0.82f, H, Body, true);
			B.Box(0, 0, H, L * 0.86f, W * 0.86f, 0.06f, Shade(Body, 0.6f));
			for (int32 Floor = 0; Floor < 4; ++Floor)
			{
				const float Z = 0.18f + Floor * 0.3f;
				B.Box(L * 0.41f, 0, Z, 0.02f, W * 0.7f, 0.1f, Glass);
				B.Box(-L * 0.41f, 0, Z, 0.02f, W * 0.7f, 0.1f, Glass);
			}
			B.Box(-L * 0.15f, W * 0.2f, H + 0.06f, 0.35f, 0.3f, 0.18f, DarkConcrete);              // rooftop plant room
		}

		void BuildWorkshop(FBuilder& B, float L, float W, const FLinearColor& Body)
		{
			const float H = 0.45f;
			B.Box(0, 0, 0, L * 0.85f, W * 0.8f, H, Body, true);
			for (int32 i = 0; i < 3; ++i)                                                           // sawtooth roof
			{
				const float X = -L * 0.3f + i * L * 0.3f;
				B.Part(B.CubeMesh, FVector(X, 0, H + 0.08f), FVector(0.32f, W * 0.78f, 0.06f), Shade(Body, 0.55f), FRotator(-25.0f, 0, 0));
				B.Box(X + 0.13f, 0, H, 0.02f, W * 0.7f, 0.14f, Glass);
			}
			B.Box(L * 0.43f, -W * 0.2f, 0, 0.02f, 0.4f, 0.32f, DarkConcrete);                     // roller door
			B.Cyl(-L * 0.3f, W * 0.3f, H, 0.12f, 0.55f, DarkConcrete);                             // chimney
			B.Marker(SmokeTag, -L * 0.3f, W * 0.3f, H + 0.6f);
		}

		void BuildFactory(FBuilder& B, float L, float W, const FLinearColor& Body)
		{
			const float H = 0.75f;
			B.Box(-L * 0.05f, 0, 0, L * 0.75f, W * 0.85f, H, Body, true);
			B.Box(L * 0.36f, W * 0.2f, 0, L * 0.2f, W * 0.35f, 0.4f, Shade(Body, 0.8f), true);    // loading bay
			B.Box(L * 0.32f, -W * 0.25f, 0, 0.02f, 0.6f, 0.4f, Glass);
			B.Cyl(-L * 0.25f, -W * 0.25f, H, 0.2f, 1.4f, DarkConcrete);                           // chimneys
			B.Cyl(-L * 0.25f, W * 0.05f, H, 0.2f, 1.1f, DarkConcrete);
			B.Cyl(-L * 0.25f, -W * 0.25f, H + 1.3f, 0.21f, 0.1f, Srgb(0xC0, 0x39, 0x2B));
			B.Marker(SmokeTag, -L * 0.25f, -W * 0.25f, H + 1.45f);
			B.Marker(SmokeTag, -L * 0.25f, W * 0.05f, H + 1.15f);
			for (int32 i = 0; i < 2; ++i)                                                           // storage tanks
			{
				B.Cyl(L * 0.2f, -W * 0.1f + i * 0.45f * -1.0f, H * 0.0f, 0.35f, 0.5f, Concrete);
			}
		}

		void BuildTownHall(FBuilder& B, float L, float W, const FLinearColor& Body)
		{
			B.Box(0, 0, 0, L * 0.86f, W * 0.86f, 0.06f, Concrete);                                // plaza
			B.Box(-L * 0.08f, 0, 0.06f, L * 0.55f, W * 0.75f, 0.7f, Body, true);
			B.GableRoof(-L * 0.08f, 0, 0.76f, L * 0.6f, W * 0.8f, Srgb(0x4A, 0x5A, 0x78));
			for (int32 i = -2; i <= 2; ++i)                                                         // columns
			{
				B.Cyl(L * 0.22f, i * W * 0.14f, 0.06f, 0.1f, 0.6f, White);
			}
			B.Box(L * 0.22f, 0, 0.66f, 0.18f, W * 0.72f, 0.08f, White);
			B.Box(-L * 0.08f, 0, 0.76f, 0.4f, 0.4f, 1.1f, Body, true);                            // clock tower
			B.Box(-L * 0.08f + 0.2f, 0, 1.5f, 0.02f, 0.22f, 0.22f, White);
			B.Cone(-L * 0.08f, 0, 1.86f, 0.5f, 0.6f, Srgb(0x4A, 0x5A, 0x78));
		}

		void BuildSchool(FBuilder& B, float L, float W, const FLinearColor& Body)
		{
			B.Box(-L * 0.12f, 0, 0, L * 0.55f, W * 0.85f, 0.65f, Body, true);
			B.Box(L * 0.22f, -W * 0.3f, 0, L * 0.3f, W * 0.25f, 0.5f, Body, true);
			B.Box(-L * 0.12f, 0, 0.65f, L * 0.58f, W * 0.88f, 0.05f, Shade(Body, 0.55f));
			for (int32 i = -2; i <= 2; ++i)
			{
				B.Box(L * 0.155f, i * W * 0.15f, 0.25f, 0.02f, 0.25f, 0.2f, Glass);
			}
			B.Box(L * 0.25f, W * 0.15f, 0, L * 0.3f, W * 0.45f, 0.02f, Srgb(0xC8, 0x6B, 0x4A));  // playground
			B.Cyl(L * 0.4f, W * 0.38f, 0, 0.03f, 1.0f, White);                                     // flag
			B.Box(L * 0.4f, W * 0.38f + 0.12f, 0.8f, 0.01f, 0.22f, 0.15f, Srgb(0x2F, 0x8F, 0x5A));
		}

		void BuildClinic(FBuilder& B, float L, float W)
		{
			B.Box(0, 0, 0, L * 0.8f, W * 0.8f, 0.6f, White, true);
			B.Box(0, 0, 0.6f, L * 0.84f, W * 0.84f, 0.05f, DarkConcrete);
			const FLinearColor Red = Srgb(0xD6, 0x2D, 0x2D);
			B.Box(0, 0, 0.65f, 0.6f, 0.18f, 0.03f, Red);                                           // roof cross
			B.Box(0, 0, 0.65f, 0.18f, 0.6f, 0.03f, Red);
			B.Box(L * 0.4f, 0, 0, 0.02f, 0.5f, 0.3f, Glass);
			B.Box(L * 0.46f, 0, 0.3f, 0.15f, 0.6f, 0.03f, Red);                                    // canopy
		}

		void BuildMarket(FBuilder& B, float L, float W, FRandomStream& Rand)
		{
			B.Box(0, 0, 0, L * 0.92f, W * 0.92f, 0.04f, Srgb(0xD8, 0xC8, 0xA8), true);           // paving
			static const FLinearColor Awnings[] = { Srgb(0xE0, 0x4F, 0x4F), Srgb(0x4F, 0x8F, 0xE0), Srgb(0xF0, 0xB0, 0x30), Srgb(0x5F, 0xB8, 0x5F) };
			for (int32 Ix = -1; Ix <= 1; ++Ix)
			{
				for (int32 Iy = -1; Iy <= 1; Iy += 2)
				{
					const float X = Ix * L * 0.28f, Y = Iy * W * 0.25f;
					B.Box(X, Y, 0.04f, 0.4f, 0.3f, 0.18f, Srgb(0x9A, 0x70, 0x48));               // counter
					B.Box(X, Y, 0.34f, 0.5f, 0.42f, 0.04f, Awnings[Rand.RandRange(0, 3)], false, FRotator(0, 0, 8.0f));
					B.Cyl(X - 0.2f, Y, 0.04f, 0.03f, 0.32f, Trunk);
					B.Cyl(X + 0.2f, Y, 0.04f, 0.03f, 0.32f, Trunk);
				}
			}
			B.Tree(0, 0, 1.4f, Rand);                                                               // centre tree
		}

		void BuildPark(FBuilder& B, float L, float W, FRandomStream& Rand)
		{
			B.Box(0, 0, 0, L * 0.94f, W * 0.94f, 0.03f, Srgb(0x5E, 0xB0, 0x4E), true);
			B.Box(0, 0, 0.03f, L * 0.94f, 0.12f, 0.005f, Srgb(0xD8, 0xC8, 0xA8));                 // path
			const int32 Trees = FMath::Max(3, FMath::RoundToInt(L * W * 3.0f));
			for (int32 i = 0; i < Trees; ++i)
			{
				float X = Rand.FRandRange(-L * 0.38f, L * 0.38f);
				float Y = Rand.FRandRange(-W * 0.38f, W * 0.38f);
				if (FMath::Abs(Y) < 0.12f)
				{
					Y += Y < 0.0f ? -0.15f : 0.15f;
				}
				B.Tree(X, Y, Rand.FRandRange(0.8f, 1.2f), Rand);
			}
			B.Box(L * 0.25f, 0.12f, 0.03f, 0.2f, 0.05f, 0.05f, Trunk);                             // bench
		}

		void BuildCoalPlant(FBuilder& B, float L, float W, const FLinearColor& Body)
		{
			B.Box(0, 0, 0, L * 0.96f, W * 0.96f, 0.03f, DarkConcrete);                            // yard
			B.Box(L * 0.1f, -W * 0.18f, 0.03f, L * 0.4f, W * 0.4f, 1.0f, Body, true);            // boiler house
			B.Box(L * 0.1f, -W * 0.18f, 1.03f, L * 0.42f, W * 0.42f, 0.06f, Shade(Body, 0.6f));
			for (int32 i = 0; i < 2; ++i)                                                           // cooling towers
			{
				const float Y = W * 0.22f;
				const float X = -L * 0.2f + i * L * 0.35f;
				B.Cyl(X, Y, 0.03f, 1.3f, 1.6f, Concrete, true);
				B.Cyl(X, Y, 1.63f, 1.2f, 0.12f, Shade(Concrete, 0.85f));
				B.Marker(SteamTag, X, Y, 1.8f);
			}
			B.Cyl(-L * 0.25f, -W * 0.3f, 0.03f, 0.3f, 3.2f, Concrete, true);                    // chimney
			B.Cyl(-L * 0.25f, -W * 0.3f, 2.9f, 0.32f, 0.15f, Srgb(0xC0, 0x39, 0x2B));
			B.Cyl(-L * 0.25f, -W * 0.3f, 3.1f, 0.32f, 0.1f, Srgb(0xC0, 0x39, 0x2B));
			B.Marker(SmokeTag, -L * 0.25f, -W * 0.3f, 3.25f);
			B.Ball(L * 0.32f, W * 0.3f, 0.0f, 1.0f, 0.4f, Srgb(0x1E, 0x1C, 0x1C));               // coal pile
			B.Ball(L * 0.38f, W * 0.05f, 0.0f, 0.7f, 0.28f, Srgb(0x1E, 0x1C, 0x1C));
		}

		void BuildSolar(FBuilder& B, float L, float W, const FLinearColor& Panel)
		{
			B.Box(0, 0, 0, L * 0.94f, W * 0.94f, 0.02f, Srgb(0xA8, 0xA2, 0x92), true);           // gravel
			const int32 Rows = FMath::Max(1, FMath::RoundToInt(L * 1.3f));
			const float RowGap = L * 0.85f / Rows;
			for (int32 r = 0; r < Rows; ++r)
			{
				const float X = -L * 0.42f + RowGap * (r + 0.5f);
				B.Part(B.CubeMesh, FVector(X, 0, 0.18f), FVector(RowGap * 0.75f, W * 0.84f, 0.025f), Panel, FRotator(25.0f, 0, 0));
				B.Box(X, 0, 0.02f, 0.03f, W * 0.8f, 0.12f, DarkConcrete);                          // frame
			}
		}

		void BuildWind(FBuilder& B, float L, const FLinearColor& Accent)
		{
			const float Scale = L >= 2.0f ? 2.2f : 1.0f;                                            // community turbines are much taller
			const float TowerH = 1.8f * Scale;
			B.Box(0, 0, 0, 0.5f * Scale * 0.5f + 0.2f, 0.5f * Scale * 0.5f + 0.2f, 0.04f, Concrete);
			B.Cyl(0, 0, 0.04f, 0.09f * Scale, TowerH, White, true);
			B.Box(-0.02f * Scale, 0, TowerH, 0.26f * Scale, 0.11f * Scale, 0.11f * Scale, White, true);   // nacelle
			B.Box(-0.02f * Scale, 0, TowerH + 0.11f * Scale, 0.26f * Scale, 0.115f * Scale, 0.015f * Scale, Accent);

			// Hub spins about the forward axis; blades hang off it.
			USceneComponent* Hub = NewObject<USceneComponent>(B.Actor);
			Hub->SetupAttachment(B.Root);
			Hub->SetMobility(EComponentMobility::Movable);
			Hub->SetRelativeLocation(FVector(0.14f * Scale, 0, TowerH + 0.055f * Scale) * B.T);
			Hub->RegisterComponent();
			B.Actor->AddInstanceComponent(Hub);
			B.Part(B.SphereMesh, FVector::ZeroVector, FVector(0.08f * Scale), White, FRotator::ZeroRotator, Hub);
			const float BladeL = 0.85f * Scale;
			for (int32 i = 0; i < 3; ++i)
			{
				const FRotator R(0.0f, 0.0f, i * 120.0f);
				B.Part(B.CubeMesh, R.RotateVector(FVector(0, 0, BladeL * 0.5f)), FVector(0.015f * Scale, 0.07f * Scale, BladeL), White, R, Hub);
			}
			URotatingMovementComponent* Spin = NewObject<URotatingMovementComponent>(B.Actor);
			Spin->SetUpdatedComponent(Hub);
			Spin->RotationRate = FRotator(0.0f, 0.0f, Scale > 1.5f ? 70.0f : 140.0f);
			Spin->RegisterComponent();
			B.Actor->AddInstanceComponent(Spin);
		}

		void BuildBattery(FBuilder& B, float L, float W, const FLinearColor& Accent)
		{
			B.Box(0, 0, 0, L * 0.92f, W * 0.92f, 0.04f, Concrete);
			const int32 Units = FMath::Max(2, FMath::RoundToInt(W * 1.5f));
			const float Gap = W * 0.8f / Units;
			for (int32 i = 0; i < Units; ++i)
			{
				const float Y = -W * 0.4f + Gap * (i + 0.5f);
				B.Box(-L * 0.05f, Y, 0.04f, L * 0.6f, Gap * 0.75f, 0.42f, White, true);
				B.Box(-L * 0.05f, Y, 0.46f, L * 0.6f, Gap * 0.75f, 0.03f, Accent);
				B.Box(L * 0.25f + 0.005f, Y, 0.12f, 0.01f, Gap * 0.5f, 0.2f, DarkConcrete);        // vents
			}
			B.Box(L * 0.38f, -W * 0.3f, 0.04f, 0.25f, 0.25f, 0.3f, DarkConcrete);                 // inverter
		}
	}

	AActor* Spawn(UWorld* World, const UWindwardBuildingData* Data, const FVector& GroundCenter, float Yaw, float TileSize,
		int32 VariationSeed, UMaterialInterface* FlatMaterial)
	{
		if (!World || !Data)
		{
			return nullptr;
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Actor)
		{
			return nullptr;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Root->SetMobility(EComponentMobility::Movable);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->AddInstanceComponent(Root);
		Actor->SetActorLocationAndRotation(GroundCenter, FRotator(0.0f, Yaw, 0.0f));

		FBuilder B;
		B.Actor = Actor;
		B.Root = Root;
		B.Mat = FlatMaterial;
		B.T = TileSize;
		B.CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		B.CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		B.ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		B.SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

		FRandomStream Rand(VariationSeed * 7919 + 17);
		const float L = Data->Footprint.X;
		const float W = Data->Footprint.Y;
		const FLinearColor Color = Data->GetCategoryColor();
		const FString Name = Data->GetName();

		switch (Data->Role)
		{
		case EWindwardRole::Home:
			if (L * W >= 4.0f) BuildFlats(B, L, W, Color); else BuildHouse(B, Color, Rand);
			break;
		case EWindwardRole::Industry:
			if (L * W >= 9.0f) BuildFactory(B, L, W, Color); else BuildWorkshop(B, L, W, Color);
			break;
		case EWindwardRole::Service:
			if (Name.Contains(TEXT("School"))) BuildSchool(B, L, W, Color);
			else if (Name.Contains(TEXT("Clinic"))) BuildClinic(B, L, W);
			else BuildTownHall(B, L, W, Color);
			break;
		case EWindwardRole::Market:    BuildMarket(B, L, W, Rand); break;
		case EWindwardRole::Park:      BuildPark(B, L, W, Rand); break;
		case EWindwardRole::CoalPlant: BuildCoalPlant(B, L, W, Color); break;
		case EWindwardRole::Solar:     BuildSolar(B, L, W, Color); break;
		case EWindwardRole::Wind:      BuildWind(B, L, Color); break;
		case EWindwardRole::Battery:   BuildBattery(B, L, W, Color); break;
		default:                       B.Box(0, 0, 0, L * 0.85f, W * 0.85f, 0.6f, Color, true); break;
		}
		return Actor;
	}
}
