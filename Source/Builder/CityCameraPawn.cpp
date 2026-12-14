#include "CityCameraPawn.h"
#include "GridManager.h"
#include "Kismet/GameplayStatics.h"

#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"

ACityCameraPawn::ACityCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(SceneRoot);
	SpringArm->TargetArmLength = DefaultZoomLength;
	SpringArm->bDoCollisionTest = false;
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bInheritPitch = false;
	SpringArm->bInheritYaw = false;
	SpringArm->bInheritRoll = false;
	SpringArm->SetRelativeRotation(FRotator(DefaultPitch, DefaultYaw, 0.0f));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
}

void ACityCameraPawn::BeginPlay()
{
	Super::BeginPlay();

	TargetLocation = GetActorLocation();
	TargetZoomLength = FMath::Clamp(DefaultZoomLength, MinZoomLength, MaxZoomLength);
	SpringArm->TargetArmLength = TargetZoomLength;

	CurrentYaw = TargetYaw = DefaultYaw;
	CurrentPitch = TargetPitch = FMath::Clamp(DefaultPitch, MinPitch, MaxPitch);
	SpringArm->SetRelativeRotation(FRotator(CurrentPitch, CurrentYaw, 0.0f));
}

void ACityCameraPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (!PlayerInputComponent)
	{
		return;
	}

	PlayerInputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ACityCameraPawn::HandleZoomIn);
	PlayerInputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ACityCameraPawn::HandleZoomOut);
}

void ACityCameraPawn::HandleZoomIn()
{
	ApplyZoomStep(-1.0f);
}

void ACityCameraPawn::HandleZoomOut()
{
	ApplyZoomStep(1.0f);
}

void ACityCameraPawn::ApplyZoomStep(float Direction)
{
	const float StepAmount = FMath::Max(TargetZoomLength * ZoomStepFraction, 120.0f);
	TargetZoomLength = FMath::Clamp(TargetZoomLength + Direction * StepAmount, MinZoomLength, MaxZoomLength);
}

bool ACityCameraPawn::GetMouseDragDelta(APlayerController* PC, float& OutDeltaX, float& OutDeltaY)
{
	OutDeltaX = 0.0f;
	OutDeltaY = 0.0f;

	float MouseX = 0.0f;
	float MouseY = 0.0f;
	const bool bGotScreenPos = PC->GetMousePosition(MouseX, MouseY);
	const FVector2D CurrentMousePos(MouseX, MouseY);

	if (!bHasLastMousePos)
	{
		if (bGotScreenPos)
		{
			LastMousePos = CurrentMousePos;
		}
		bHasLastMousePos = true;
		return false;
	}

	if (bGotScreenPos)
	{
		OutDeltaX = CurrentMousePos.X - LastMousePos.X;
		OutDeltaY = CurrentMousePos.Y - LastMousePos.Y;
		LastMousePos = CurrentMousePos;
	}

	// Fallback if viewport capture locked the cursor position while dragging.
	if (FMath::IsNearlyZero(OutDeltaX) && FMath::IsNearlyZero(OutDeltaY))
	{
		float InputDX = 0.0f;
		float InputDY = 0.0f;
		PC->GetInputMouseDelta(InputDX, InputDY);
		if (!FMath::IsNearlyZero(InputDX) || !FMath::IsNearlyZero(InputDY))
		{
			OutDeltaX = InputDX * 14.0f;
			OutDeltaY = -InputDY * 14.0f;
		}
	}

	return !FMath::IsNearlyZero(OutDeltaX) || !FMath::IsNearlyZero(OutDeltaY);
}

void ACityCameraPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	// Scale pan speed modestly with zoom distance so close-up and zoomed-out panning both feel natural.
	const float CurrentArmLen = SpringArm ? SpringArm->TargetArmLength : TargetZoomLength;
	const float ZoomScale = FMath::Clamp(0.45f + 0.55f * (CurrentArmLen / 2000.0f), 0.35f, 3.0f);

	const FRotator YawOnly(0.0f, CurrentYaw, 0.0f);
	const FVector FlatForward = FRotationMatrix(YawOnly).GetUnitAxis(EAxis::X);
	const FVector FlatRight = FRotationMatrix(YawOnly).GetUnitAxis(EAxis::Y);

	// 1. WASD Pan on XY plane
	FVector2D KeyInput(0.0f, 0.0f);
	if (PC->IsInputKeyDown(EKeys::W)) { KeyInput.X += 1.0f; }
	if (PC->IsInputKeyDown(EKeys::S)) { KeyInput.X -= 1.0f; }
	if (PC->IsInputKeyDown(EKeys::D)) { KeyInput.Y += 1.0f; }
	if (PC->IsInputKeyDown(EKeys::A)) { KeyInput.Y -= 1.0f; }

	if (!KeyInput.IsNearlyZero())
	{
		KeyInput.Normalize();
		const FVector MoveDir = FlatForward * KeyInput.X + FlatRight * KeyInput.Y;
		TargetLocation += MoveDir * BasePanSpeed * ZoomScale * DeltaTime;
	}

	// 2. Middle-Mouse Pan & Right-Mouse Orbit/Tilt
	const bool bMiddleDown = PC->IsInputKeyDown(EKeys::MiddleMouseButton);
	const bool bRightDown = PC->IsInputKeyDown(EKeys::RightMouseButton);

	if (bMiddleDown || bRightDown)
	{
		float DeltaX = 0.0f;
		float DeltaY = 0.0f;
		if (GetMouseDragDelta(PC, DeltaX, DeltaY))
		{
			if (bMiddleDown)
			{
				const FVector DragMove = (-FlatRight * DeltaX + FlatForward * DeltaY) * MiddleMousePanSensitivity * ZoomScale;
				TargetLocation += DragMove;
			}

			if (bRightDown)
			{
				TargetYaw += DeltaX * OrbitYawSpeed;
				TargetPitch = FMath::Clamp(TargetPitch - DeltaY * OrbitPitchSpeed, MinPitch, MaxPitch);
			}
		}
	}
	else
	{
		bHasLastMousePos = false;
	}

	// 3. Smooth interpolation for Pan, Zoom, and Orbit/Tilt
	const FVector NewLoc = FMath::VInterpTo(GetActorLocation(), TargetLocation, DeltaTime, PanInterpSpeed);
	SetActorLocation(NewLoc);

	if (SpringArm)
	{
		SpringArm->TargetArmLength = FMath::FInterpTo(SpringArm->TargetArmLength, TargetZoomLength, DeltaTime, ZoomInterpSpeed);

		CurrentYaw = FMath::FInterpTo(CurrentYaw, TargetYaw, DeltaTime, RotationInterpSpeed);
		CurrentPitch = FMath::Clamp(FMath::FInterpTo(CurrentPitch, TargetPitch, DeltaTime, RotationInterpSpeed), MinPitch, MaxPitch);
		SpringArm->SetRelativeRotation(FRotator(CurrentPitch, CurrentYaw, 0.0f));
	}
}

void ACityCameraPawn::WindwardCam(int32 CellX, int32 CellY, float Zoom, float Pitch, float Yaw)
{
	if (const AGridManager* Grid = Cast<AGridManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AGridManager::StaticClass())))
	{
		const FVector Cell = Grid->GridToWorld(FIntPoint(CellX, CellY));
		TargetLocation = FVector(Cell.X, Cell.Y, GetActorLocation().Z);
	}
	TargetZoomLength = FMath::Clamp(Zoom, MinZoomLength, MaxZoomLength);
	TargetPitch = FMath::Clamp(Pitch, MinPitch, MaxPitch);
	TargetYaw = Yaw;
}
