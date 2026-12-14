#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "CityCameraPawn.generated.h"

class USpringArmComponent;
class UCameraComponent;

UCLASS(Blueprintable)
class BUILDER_API ACityCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	ACityCameraPawn();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Components")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera|Components")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom", meta = (ClampMin = "100.0"))
	float MinZoomLength = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom", meta = (ClampMin = "500.0"))
	float MaxZoomLength = 8000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float DefaultZoomLength = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom", meta = (ClampMin = "0.01", ClampMax = "0.9"))
	float ZoomStepFraction = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom", meta = (ClampMin = "0.1"))
	float ZoomInterpSpeed = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan", meta = (ClampMin = "10.0"))
	float BasePanSpeed = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan", meta = (ClampMin = "0.1"))
	float MiddleMousePanSensitivity = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan", meta = (ClampMin = "0.1"))
	float PanInterpSpeed = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit", meta = (ClampMin = "0.01"))
	float OrbitYawSpeed = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit", meta = (ClampMin = "0.01"))
	float OrbitPitchSpeed = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float MinPitch = -80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float MaxPitch = -20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float DefaultPitch = -45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit")
	float DefaultYaw = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Orbit", meta = (ClampMin = "0.1"))
	float RotationInterpSpeed = 14.0f;

protected:
	/**
	 * Console: frames the camera on a grid cell. WindwardCam 20 15 4000 -50 30 = look at cell (20,15), arm 4000, pitch -50, yaw 30.
	 * Handy for lining up recording shots.
	 */
	UFUNCTION(Exec, BlueprintCallable, Category = "Camera")
	void WindwardCam(int32 CellX, int32 CellY, float Zoom = 4000.0f, float Pitch = -50.0f, float Yaw = 0.0f);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void HandleZoomIn();
	void HandleZoomOut();
	void ApplyZoomStep(float Direction);
	bool GetMouseDragDelta(APlayerController* PC, float& OutDeltaX, float& OutDeltaY);

	FVector TargetLocation = FVector::ZeroVector;
	float TargetZoomLength = 2500.0f;
	float TargetYaw = 0.0f;
	float TargetPitch = -45.0f;
	float CurrentYaw = 0.0f;
	float CurrentPitch = -45.0f;

	bool bHasLastMousePos = false;
	FVector2D LastMousePos = FVector2D::ZeroVector;
};
