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
 * Edges: the block declares all twelve, then on BeginPlay looks at what's around each one and
 * keeps only real lips. For each of an edge's two faces taken as the floor, the edge is a lip
 * when the floor face is open above, the other face is open beside it, and there is more than a
 * step's drop below it. So vertical corners only serve the orientations that stand on their
 * faces, stairs and seams between flush blocks can't be grabbed, and each edge serves at most
 * two orientations (Daniel, 2026-12-08). Edges that are no lip at all are disabled.
 *
 * Marked lips are the top four edges, drawn as dark strips: with the console variable
 * eg.Edges.All 0 only marked lips can be grabbed.
 */
UCLASS()
class THEEVERGARDEN_API AEgBlock : public AActor
{
	GENERATED_BODY()

public:
	AEgBlock();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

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

	/** Edge Index's direction and the outward normals of its two faces, in the block's space. */
	static void GetEdgeFrame(int32 Index, FVector& OutAlong, FVector& OutNormalB, FVector& OutNormalC);

private:
	/** Keep only the edges that are real lips, and for which orientations. */
	void FindLips();

public:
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
