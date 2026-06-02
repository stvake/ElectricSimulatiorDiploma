#pragma once

#include "CoreMinimal.h"
#include "ElectronicComponent.h"
#include "WireComponent.generated.h"

UCLASS()
class AWireComponent : public AElectronicComponent
{
    GENERATED_BODY()

public:
    AWireComponent();

    // Second leg of the wire
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wire")
    class UStaticMeshComponent* Leg2Mesh;

    // Straight bare metal body connecting the two legs
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wire")
    class UStaticMeshComponent* WireBodyMesh;

    // Thicker insulation wrapped around the wire body
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wire")
    class UStaticMeshComponent* IsolatingCoverMesh;

    // Insulation color
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wire")
    FLinearColor CoverColor = FLinearColor::Black;

    // Spheres that smooth the junction between each leg and the wire body
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wire")
    class UStaticMeshComponent* SmoothingSphere1;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wire")
    class UStaticMeshComponent* SmoothingSphere2;

    // Total breadboard holes spanned by the wire, including both legs
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wire Settings")
    int32 WireLengthHoles = 3;

    // Distance between adjacent breadboard holes, in UE units
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wire Settings")
    float GridSpacing = 10.2f;

    // Height offset of the wire body above the breadboard surface
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wire Settings")
    float BodyHeightOffset = 15.0f;

    // Rebuilds wire geometry whenever a property changes
    virtual void OnConstruction(const FTransform& Transform) override;

    virtual TMap<FString, FString> GetEditableProperties() const override;
    virtual void SetProperties(const TMap<FString, float>& Props) override;

private:
    // Dynamic material instance driving the insulation color
    UPROPERTY()
    class UMaterialInstanceDynamic* DynamicMat;

protected:
    // Creates the dynamic material instance for the insulation
    virtual void BeginPlay() override;
};