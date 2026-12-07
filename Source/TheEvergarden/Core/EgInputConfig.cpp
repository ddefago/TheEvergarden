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
	SqueezeLeft  = MakeAction(this, TEXT("IA_SqueezeLeft"), EInputActionValueType::Axis1D);
	SqueezeRight = MakeAction(this, TEXT("IA_SqueezeRight"), EInputActionValueType::Axis1D);
	GravityToLookedAtSurface = MakeAction(this, TEXT("IA_GravityToLookedAtSurface"), EInputActionValueType::Boolean);
	GravityShareWithLookedAt = MakeAction(this, TEXT("IA_GravityShareWithLookedAt"), EInputActionValueType::Boolean);
	GravityResetMine = MakeAction(this, TEXT("IA_GravityResetMine"), EInputActionValueType::Boolean);
	GravityResetAll  = MakeAction(this, TEXT("IA_GravityResetAll"), EInputActionValueType::Boolean);
	ToggleDoorway    = MakeAction(this, TEXT("IA_ToggleDoorway"), EInputActionValueType::Boolean);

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

	// Hands. Gamepad is the real scheme (Daniel's ruling): R1 reach-and-grab, R2 squeeze; L1/L2 for left.
	C->MapKey(ReachRight, EKeys::Gamepad_RightShoulder);
	C->MapKey(ReachLeft, EKeys::Gamepad_LeftShoulder);
	C->MapKey(SqueezeRight, EKeys::Gamepad_RightTriggerAxis);
	C->MapKey(SqueezeLeft, EKeys::Gamepad_LeftTriggerAxis);

	// Keyboard/mouse stand-in until a proper scheme is designed: mouse buttons reach and grab,
	// E / Q squeeze (full strength; keys aren't analog).
	C->MapKey(ReachRight, EKeys::RightMouseButton);
	C->MapKey(ReachLeft, EKeys::LeftMouseButton);
	C->MapKey(SqueezeRight, EKeys::E);
	C->MapKey(SqueezeLeft, EKeys::Q);

	// Gravity test tools: D-pad on the gamepad, G / H / R / T on the keyboard.
	C->MapKey(GravityToLookedAtSurface, EKeys::Gamepad_DPad_Up);
	C->MapKey(GravityToLookedAtSurface, EKeys::G);
	C->MapKey(GravityShareWithLookedAt, EKeys::Gamepad_DPad_Right);
	C->MapKey(GravityShareWithLookedAt, EKeys::H);
	C->MapKey(GravityResetMine, EKeys::Gamepad_DPad_Down);
	C->MapKey(GravityResetMine, EKeys::R);
	C->MapKey(GravityResetAll, EKeys::Gamepad_DPad_Left);
	C->MapKey(GravityResetAll, EKeys::T);

	// Doorways: Y on the gamepad, F on the keyboard.
	C->MapKey(ToggleDoorway, EKeys::Gamepad_FaceButton_Top);
	C->MapKey(ToggleDoorway, EKeys::F);
}
