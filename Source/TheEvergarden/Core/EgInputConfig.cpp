// The Evergarden

#include "Core/EgInputConfig.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"

namespace EgInput
{
	static UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, FName(Name), RF_Transient);
		Action->ValueType = Type;
		return Action;
	}

	template <typename TModifier>
	static TModifier* AddModifier(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping)
	{
		TModifier* Modifier = NewObject<TModifier>(Context, NAME_None, RF_Transient);
		Mapping.Modifiers.Add(Modifier);
		return Modifier;
	}

	static void MapNegated(UInputMappingContext* Context, const UInputAction* Action, const FKey& Key, bool bX, bool bY)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		UInputModifierNegate* Negate = AddModifier<UInputModifierNegate>(Context, Mapping);
		Negate->bX = bX;
		Negate->bY = bY;
		Negate->bZ = false;
	}

	static void MapScaled(UInputMappingContext* Context, const UInputAction* Action, const FKey& Key, float Scale)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		AddModifier<UInputModifierScalar>(Context, Mapping)->Scalar = FVector(Scale);
	}
}

UEgInputConfig* UEgInputConfig::Create(UObject* Outer)
{
	UEgInputConfig* Config = NewObject<UEgInputConfig>(Outer, NAME_None, RF_Transient);
	Config->Build();
	return Config;
}

void UEgInputConfig::Build()
{
	using namespace EgInput;

	Move       = MakeAction(this, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	Look       = MakeAction(this, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	Jump       = MakeAction(this, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	ReachLeft  = MakeAction(this, TEXT("IA_ReachLeft"), EInputActionValueType::Boolean);
	ReachRight = MakeAction(this, TEXT("IA_ReachRight"), EInputActionValueType::Boolean);
	GraspLeft  = MakeAction(this, TEXT("IA_GraspLeft"), EInputActionValueType::Axis1D);
	GraspRight = MakeAction(this, TEXT("IA_GraspRight"), EInputActionValueType::Axis1D);

	Mapping = NewObject<UInputMappingContext>(this, TEXT("IMC_Evergarden"), RF_Transient);
	UInputMappingContext* C = Mapping;

	// Move: left stick, or WASD (W/S swizzled onto Y, A/S negated).
	{
		FEnhancedActionKeyMapping& Stick = C->MapKey(Move, EKeys::Gamepad_Left2D);
		AddModifier<UInputModifierDeadZone>(C, Stick);
	}
	{
		FEnhancedActionKeyMapping& W = C->MapKey(Move, EKeys::W);
		AddModifier<UInputModifierSwizzleAxis>(C, W);
	}
	{
		FEnhancedActionKeyMapping& S = C->MapKey(Move, EKeys::S);
		AddModifier<UInputModifierSwizzleAxis>(C, S);
		AddModifier<UInputModifierNegate>(C, S);
	}
	MapNegated(C, Move, EKeys::A, /*X*/ true, /*Y*/ false);
	C->MapKey(Move, EKeys::D);

	// Look: right stick or mouse. Y is negated as in Epic's templates.
	{
		FEnhancedActionKeyMapping& Stick = C->MapKey(Look, EKeys::Gamepad_Right2D);
		AddModifier<UInputModifierDeadZone>(C, Stick);
		UInputModifierNegate* Negate = AddModifier<UInputModifierNegate>(C, Stick);
		Negate->bX = false;
		Negate->bY = true;
		Negate->bZ = false;
	}
	MapNegated(C, Look, EKeys::Mouse2D, /*X*/ false, /*Y*/ true);

	// Jump.
	C->MapKey(Jump, EKeys::Gamepad_FaceButton_Bottom);
	C->MapKey(Jump, EKeys::SpaceBar);

	// Hands. Gamepad is the real scheme (Daniel's ruling): R1 reach, R2 grasp; L1/L2 for left.
	C->MapKey(ReachRight, EKeys::Gamepad_RightShoulder);
	C->MapKey(ReachLeft, EKeys::Gamepad_LeftShoulder);
	C->MapKey(GraspRight, EKeys::Gamepad_RightTriggerAxis);
	C->MapKey(GraspLeft, EKeys::Gamepad_LeftTriggerAxis);

	// Keyboard/mouse stand-in until a proper scheme is designed. Mouse buttons hold without
	// squeezing (a light trigger press); C / Z are a full squeeze.
	C->MapKey(ReachRight, EKeys::E);
	C->MapKey(ReachLeft, EKeys::Q);
	MapScaled(C, GraspRight, EKeys::RightMouseButton, 0.25f);
	MapScaled(C, GraspLeft, EKeys::LeftMouseButton, 0.25f);
	C->MapKey(GraspRight, EKeys::C);
	C->MapKey(GraspLeft, EKeys::Z);
}
