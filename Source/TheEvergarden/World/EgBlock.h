// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgBlock.generated.h"

class UEgHandleComponent;
class UStaticMeshComponent;

/**
 * The kit's basic mass piece: a box sized in grid units (EgMetrics::Unit, 50 cm), with all twelve
 * of its edges as grippable edge handles. Its pivot is the middle of its bottom face, so it sits
 * on whatever floor it's placed on.
 *
 * Edges: every edge is an edge handle (unless the block is Sheer), so climbing is decided by
 * height alone. Marked lips are the top four edges, drawn as dark strips: with the console
 * variable eg.Edges.All 0 only marked lips can be grabbed, to compare the two ways of building.
 */
UCLASS()
class THEEVERGARDEN_API AEgBlock : public AActor
{
	GENERATED_BODY()

public:
	AEgBlock();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Size in grid units (50 cm each): X depth, Y width, Z height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Block", meta = (ClampMin = "1"))
	FIntVector SizeUnits = FIntVector(4, 4, 2);

	/** No grippable edges at all (polished, glazed, too smooth to hold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Block")
	bool bSheer = false;

	/** Mark the four top edges as lips: drawn, and grippable even with eg.Edges.All 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Block")
	bool bMarkTopEdges = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Block")
	FLinearColor Color = FLinearColor(0.55f, 0.55f, 0.55f);

	FVector GetSizeCm() const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Evergarden|Block")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Along X (4), along Y (4), along Z (4). */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden|Block")
	TArray<TObjectPtr<UEgHandleComponent>> Edges;

	/** Dark strips on the top edges, shown when bMarkTopEdges. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden|Block")
	TArray<TObjectPtr<UStaticMeshComponent>> LipMarks;
};
