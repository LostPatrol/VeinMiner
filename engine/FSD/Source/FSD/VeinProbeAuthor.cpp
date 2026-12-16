// Generate and package Vein Miner's gameplay, settings and diagnostic Blueprints.
#include "VeinProbeAuthor.h"
#include "VeinTerrainTypes.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/SaveGame.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_ClassDynamicCast.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetClassDefaults.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_MakeArray.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetInputLibrary.h"
#include "Kismet/KismetInternationalizationLibrary.h"
#include "Kismet/BlueprintSetLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetTextLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Texture2D.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/InputKeySelector.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/SpinBox.h"
#include "Components/TextBlock.h"
#include "WidgetBlueprint.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FSD, "FSD");

namespace
{
using K2 = UEdGraphSchema_K2;
using Game = UGameplayStatics;
using Math = UKismetMathLibrary;
using Strings = UKismetStringLibrary;
using System = UKismetSystemLibrary;

// Only the owned Blueprint packages belong to the probe Pak.
constexpr TCHAR InitPath[] = TEXT("/Game/VeinMinerProbe/InitCave");
constexpr TCHAR ReceiptPath[] = TEXT("/Game/VeinMinerProbe/SG_VeinProbe");
constexpr TCHAR GoldMaskPath[] = TEXT("/Game/VeinMinerProbe/BP_GoldMask");
// Gameplay packages use their own stable namespace and only these stock wall ores.
constexpr TCHAR GameplayPath[] = TEXT("/Game/VeinMiner/InitCave");
// The co-op worker runs on the authority and has no replication channel.
constexpr TCHAR CoopSeatPath[] = TEXT("/Game/VeinMiner/BP_VeinGuestSeat");
#include "VeinMinerals.inl"

bool StockExclusive(const FVeinMineral& Mineral)
{
    return FCString::Strcmp(Mineral.Ore, TEXT("Gold_Melted")) == 0;
}
// Cover a vein branch and its neighbors to verify material masking independently of radius.
constexpr float MaskHalfSize = 64.0f;
// Keep the diagnostic slow enough for live use while reading the native operation array.
constexpr float SampleInterval = 0.08f;
// Aim far enough to select an exposed surface without navigating into it.
constexpr TCHAR AimRange[] = TEXT("500.0");
// Use short, entirely interior rays at separate offsets behind the ore face.
constexpr TCHAR ShallowOffset[] = TEXT("-12.0");
constexpr TCHAR DeepOffset[] = TEXT("-40.0");
constexpr TCHAR InteriorRange[] = TEXT("3.0");

// Allocate an editor graph node with a stable location for later inspection.
template<class T>
T* Node(UEdGraph* Graph)
{
    auto* Result = NewObject<T>(Graph);
    Graph->AddNode(Result, false, false);
    Result->CreateNewGuid();
    Result->NodePosX = 350 * (Graph->Nodes.Num() % 8);
    Result->NodePosY = 200 * (Graph->Nodes.Num() / 8);
    return Result;
}

// Select a required pin and show the available names if the schema differs.
UEdGraphPin* Pin(UEdGraphNode* Source, const TCHAR* Name)
{
    auto* Result = Source->FindPin(FName(Name));
    if (!Result)
    {
        TArray<FString> Names;
        for (auto* Candidate : Source->Pins) Names.Add(Candidate->PinName.ToString());
        UE_LOG(LogTemp, Fatal, TEXT("No %s on %s. Pins: %s"), Name, *Source->GetName(), *FString::Join(Names, TEXT(", ")));
    }
    return Result;
}

// Use the schema to resolve wildcard array types and verify each link.
void Wire(UEdGraphPin* From, UEdGraphPin* To)
{
    checkf(GetDefault<K2>()->TryCreateConnection(From, To), TEXT("Cannot connect %s.%s to %s.%s"),
        *From->GetOwningNode()->GetName(), *From->PinName.ToString(),
        *To->GetOwningNode()->GetName(), *To->PinName.ToString());
}

// Set a stock UFunction call and optional execution and object inputs.
UK2Node_CallFunction* Call(UEdGraph* Graph, UClass* Class, const TCHAR* Name,
    UEdGraphPin* Exec = nullptr, UEdGraphPin* Target = nullptr)
{
    auto* Function = Class->FindFunctionByName(FName(Name));
    checkf(Function, TEXT("Missing %s.%s"), *Class->GetName(), Name);
    auto* Result = Function->HasMetaData(TEXT("ArrayParm"))
        ? static_cast<UK2Node_CallFunction*>(Node<UK2Node_CallArrayFunction>(Graph))
        : Node<UK2Node_CallFunction>(Graph);
    Result->SetFromFunction(Function);
    Result->AllocateDefaultPins();
    if (Exec) Wire(Exec, Pin(Result, TEXT("execute")));
    if (Target) Wire(Target, Pin(Result, TEXT("self")));
    return Result;
}

// Retrieve the ordinary value output of a stock function.
UEdGraphPin* Out(UEdGraphNode* Function)
{
    return Pin(Function, TEXT("ReturnValue"));
}

// Continue an execution chain from its standard positive output.
UEdGraphPin* Then(UEdGraphNode* Source)
{
    return Pin(Source, TEXT("then"));
}

// Create a normal Actor event override.
UK2Node_Event* Event(UEdGraph* Graph, const TCHAR* Name)
{
    auto* Result = Node<UK2Node_Event>(Graph);
    Result->EventReference.SetExternalMember(FName(Name), AActor::StaticClass());
    Result->bOverrideFunction = true;
    Result->AllocateDefaultPins();
    return Result;
}

// Read a named member through the game's reflected object or this Blueprint.
UEdGraphPin* Read(UEdGraph* Graph, const TCHAR* Name, UClass* Class = nullptr, UEdGraphPin* Target = nullptr)
{
    auto* Result = Node<UK2Node_VariableGet>(Graph);
    if (Class) Result->VariableReference.SetExternalMember(FName(Name), Class);
    else Result->VariableReference.SetSelfMember(FName(Name));
    Result->AllocateDefaultPins();
    if (Target) Wire(Target, Pin(Result, TEXT("self")));
    return Pin(Result, Name);
}

// Store the value on the diagnostic actor and return the next execution pin.
UEdGraphPin* Store(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Name, UEdGraphPin* Value)
{
    auto* Result = Node<UK2Node_VariableSet>(Graph);
    Result->VariableReference.SetSelfMember(FName(Name));
    Result->AllocateDefaultPins();
    Wire(Exec, Pin(Result, TEXT("execute")));
    Wire(Value, Pin(Result, Name));
    return Then(Result);
}

// Set a Blueprint field to an explicit literal value.
UEdGraphPin* StoreLiteral(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Name, const TCHAR* Value)
{
    auto* Result = Node<UK2Node_VariableSet>(Graph);
    Result->VariableReference.SetSelfMember(FName(Name));
    Result->AllocateDefaultPins();
    Pin(Result, Name)->DefaultValue = Value;
    Wire(Exec, Pin(Result, TEXT("execute")));
    return Then(Result);
}

// Continue only if the observed runtime state is valid.
UEdGraphPin* When(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Condition)
{
    auto* Result = Node<UK2Node_IfThenElse>(Graph);
    Result->AllocateDefaultPins();
    Wire(Exec, Pin(Result, TEXT("execute")));
    Wire(Condition, Pin(Result, TEXT("Condition")));
    return Then(Result);
}

// Read fields through stock struct metadata so runtime offsets come from Shipping.
UK2Node_BreakStruct* Break(UEdGraph* Graph, UScriptStruct* Struct, UEdGraphPin* Value)
{
    auto* Result = Node<UK2Node_BreakStruct>(Graph);
    Result->StructType = Struct;
    Result->AllocateDefaultPins();
    Wire(Value, Pin(Result, *Struct->GetName()));
    return Result;
}

// Return whether a pure Blueprint object result is safe to read.
UEdGraphPin* Valid(UEdGraph* Graph, UEdGraphPin* Object)
{
    auto* IsValid = Call(Graph, System::StaticClass(), TEXT("IsValid"));
    Wire(Object, Pin(IsValid, TEXT("Object")));
    return Out(IsValid);
}

// Join filesystem-safe string fields for a Shipping receipt filename.
UEdGraphPin* Append(UEdGraph* Graph, UEdGraphPin* Base, const TCHAR* Literal, UEdGraphPin* Value = nullptr)
{
    auto* Result = Call(Graph, Strings::StaticClass(), TEXT("Concat_StrStr"));
    if (Base) Wire(Base, Pin(Result, TEXT("A")));
    else Pin(Result, TEXT("A"))->DefaultValue = Literal;
    if (Value) Wire(Value, Pin(Result, TEXT("B")));
    else if (Base) Pin(Result, TEXT("B"))->DefaultValue = Literal;
    return Out(Result);
}

// Convert a primitive or obtain an object's short name for a receipt.
UEdGraphPin* TextValue(UEdGraph* Graph, UEdGraphPin* Value, const TCHAR* Method, const TCHAR* Argument,
    UClass* Class = Strings::StaticClass())
{
    auto* Result = Call(Graph, Class, Method);
    Wire(Value, Pin(Result, Argument));
    return Out(Result);
}

// Save an empty owned object and encode the observation in its file name.
UEdGraphPin* Record(UEdGraph* Graph, UEdGraphPin* Exec, UClass* SaveClass, UEdGraphPin* Name)
{
    auto* Create = Call(Graph, Game::StaticClass(), TEXT("CreateSaveGameObject"), Exec);
    Pin(Create, TEXT("SaveGameClass"))->DefaultObject = SaveClass;
    auto* Save = Call(Graph, Game::StaticClass(), TEXT("SaveGameToSlot"), Then(Create));
    Wire(Out(Create), Pin(Save, TEXT("SaveGameObject")));
    Wire(Name, Pin(Save, TEXT("SlotName")));
    return Then(Save);
}

// Run a reflected CSG ray and leave both its status and hit struct available.
UK2Node_CallFunction* Ray(UEdGraph* Graph, UEdGraphPin* Terrain, UEdGraphPin* Start, UEdGraphPin* Direction,
    const TCHAR* Range, ELandscapeCellFilter Filter)
{
    auto* Result = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("Raycast"), nullptr, Terrain);
    Wire(Start, Pin(Result, TEXT("Start")));
    Wire(Direction, Pin(Result, TEXT("Direction")));
    Pin(Result, TEXT("MaxDistance"))->DefaultValue = Range;
    Pin(Result, TEXT("Filter"))->DefaultValue = StaticEnum<ELandscapeCellFilter>()->GetNameStringByValue(int64(Filter));
    return Result;
}

// Resolve the hit's material handle without using collision mesh or localization heuristics.
UEdGraphPin* Material(UEdGraph* Graph, UEdGraphPin* Terrain, UEdGraphPin* Handle)
{
    auto* Resolve = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("BPGetTerrainMaterial"), nullptr, Terrain);
    Wire(Handle, Pin(Resolve, TEXT("Handle")));
    return Out(Resolve);
}

// Add one point test and short interior ray to the current camera sample.
UEdGraphPin* SampleInterior(UEdGraph* Graph, UEdGraphPin* Label, UEdGraphPin* Terrain, UK2Node_BreakStruct* Surface,
    const TCHAR* Offset, ELandscapeCellFilter Filter)
{
    auto* Scale = Call(Graph, Math::StaticClass(), TEXT("Multiply_VectorFloat"));
    Wire(Pin(Surface, TEXT("Normal")), Pin(Scale, TEXT("A")));
    Pin(Scale, TEXT("B"))->DefaultValue = Offset;
    auto* Add = Call(Graph, Math::StaticClass(), TEXT("Add_VectorVector"));
    Wire(Pin(Surface, TEXT("Position")), Pin(Add, TEXT("A")));
    Wire(Out(Scale), Pin(Add, TEXT("B")));
    auto* Inside = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("IsPointInsideTerrain"), nullptr, Terrain);
    Wire(Out(Add), Pin(Inside, TEXT("Pos")));
    auto* Probe = Ray(Graph, Terrain, Out(Add), Pin(Surface, TEXT("Normal")), InteriorRange, Filter);
    auto* Hit = Break(Graph, FCSGRaycastHitInfo::StaticStruct(), Pin(Probe, TEXT("HitInfo")));
    auto* InteriorMaterial = Material(Graph, Terrain, Pin(Hit, TEXT("Material")));
    auto* PointText = TextValue(Graph, Out(Inside), TEXT("Conv_BoolToString"), TEXT("InBool"));
    auto* RayText = TextValue(Graph, Out(Probe), TEXT("Conv_BoolToString"), TEXT("InBool"));
    auto* Name = TextValue(Graph, InteriorMaterial, TEXT("GetObjectName"), TEXT("Object"), System::StaticClass());
    Label = Append(Graph, Append(Graph, Label, TEXT("_")), nullptr, PointText);
    Label = Append(Graph, Append(Graph, Label, TEXT("-")), nullptr, RayText);
    return Append(Graph, Append(Graph, Label, TEXT("-")), nullptr, Name);
}

#include "VeinTopologyAuthor.inl"
UK2Node_MacroInstance* ForEachMapping(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Array);
UEdGraphPin* CoopCast(UEdGraph* Graph, UEdGraphPin* Object, UClass* Type);
#include "VeinStockCutAuthor.inl"

#include "VeinGuestCutAuthor.inl"
#include "VeinChainProbe.inl"
#include "VeinGameplayAuthor.inl"
#include "VeinCoopAuthor.inl"

// Observe each new native carve so several dwarves can remove ore in the same tick.
void RecordCarve(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UClass* SaveClass, UEdGraphPin* Digger = nullptr)
{
    auto* State = Break(Graph, FTerrainLateJoinData::StaticStruct(),
        Read(Graph, TEXT("LateJoinData"), ADeepCSGWorld::StaticClass(), Terrain));
    auto* Array = Pin(State, TEXT("PickAxe"));
    auto* Length = Call(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_Length"));
    Wire(Array, Pin(Length, TEXT("TargetArray")));
    auto* Greater = Call(Graph, Math::StaticClass(), TEXT("Greater_IntInt"));
    Wire(Out(Length), Pin(Greater, TEXT("A")));
    Wire(Read(Graph, TEXT("ObservedCarves")), Pin(Greater, TEXT("B")));
    auto* New = When(Graph, Exec, Out(Greater));
    auto* Last = Call(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_LastIndex"));
    Wire(Array, Pin(Last, TEXT("TargetArray")));
    auto* Macros = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
    auto** Definition = Macros->MacroGraphs.FindByPredicate([](const UEdGraph* Item) {
        return Item && Item->GetFName() == TEXT("ForLoop");
    });
    check(Definition);
    auto* Loop = Node<UK2Node_MacroInstance>(Graph);
    Loop->SetMacroGraph(*Definition);
    Loop->AllocateDefaultPins();
    Wire(New, Pin(Loop, TEXT("execute")));
    Wire(Read(Graph, TEXT("ObservedCarves")), Pin(Loop, TEXT("FirstIndex")));
    Wire(Out(Last), Pin(Loop, TEXT("LastIndex")));
    auto* Entry = Call(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_Get"));
    Wire(Array, Pin(Entry, TEXT("TargetArray")));
    Wire(Pin(Loop, TEXT("Index")), Pin(Entry, TEXT("Index")));
    auto* Op = Break(Graph, FPickaxeDigOperationData::StaticStruct(), Pin(Entry, TEXT("Item")));
    auto* Number = TextValue(Graph, Pin(Op, TEXT("OperationNumber")), TEXT("Conv_IntToString"), TEXT("InInt"));
    auto* Miner = TextValue(Graph, Pin(Op, TEXT("Miner")), TEXT("GetObjectName"), TEXT("Object"), System::StaticClass());
    auto* Label = Append(Graph, nullptr, TEXT("VM_carve_"), Number);
    Label = Append(Graph, Append(Graph, Label, TEXT("_")), nullptr, Miner);
    auto* Size = TextValue(Graph, Pin(Op, TEXT("DigSize")), TEXT("Conv_FloatToString"), TEXT("InFloat"));
    Label = Append(Graph, Append(Graph, Label, TEXT("_size-")), nullptr, Size);
    auto* Body = Pin(Loop, TEXT("LoopBody"));
    ObserveBreak(Graph, SaveClass ? Record(Graph, Body, SaveClass, Label) : Body, Op, Digger);
    Store(Graph, Pin(Loop, TEXT("Completed")), TEXT("ObservedCarves"), Out(Length));
}

// Record the aimed material and interior query results while holding F8.
void RecordAim(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UClass* SaveClass)
{
    auto* PC = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerController")));
    Exec = When(Graph, Exec, Valid(Graph, PC));
    auto* Key = Call(Graph, APlayerController::StaticClass(), TEXT("IsInputKeyDown"), nullptr, PC);
    Pin(Key, TEXT("Key"))->DefaultValue = TEXT("F8");
    auto* Capture = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(Key), Pin(Capture, TEXT("A")));
    Wire(Read(Graph, TEXT("CaptureAim")), Pin(Capture, TEXT("B")));
    Exec = When(Graph, Exec, Out(Capture));
    auto* Camera = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerCameraManager")));
    Exec = When(Graph, Exec, Valid(Graph, Camera));
    auto* Start = Call(Graph, APlayerCameraManager::StaticClass(), TEXT("GetCameraLocation"), nullptr, Camera);
    auto* Rotation = Call(Graph, APlayerCameraManager::StaticClass(), TEXT("GetCameraRotation"), nullptr, Camera);
    auto* Forward = Call(Graph, Math::StaticClass(), TEXT("GetForwardVector"));
    Wire(Out(Rotation), Pin(Forward, TEXT("InRot")));
    auto* Trace = Ray(Graph, Terrain, Out(Start), Out(Forward), AimRange, ELandscapeCellFilter::Filled);
    Exec = When(Graph, Exec, Out(Trace));
    auto* Surface = Break(Graph, FCSGRaycastHitInfo::StaticStruct(), Pin(Trace, TEXT("HitInfo")));
    auto* Ore = Material(Graph, Terrain, Pin(Surface, TEXT("Material")));
    Exec = When(Graph, Exec, Valid(Graph, Ore));
    auto* OreName = TextValue(Graph, Ore, TEXT("GetObjectName"), TEXT("Object"), System::StaticClass());
    auto* Label = Append(Graph, nullptr, TEXT("VM_aim_"), OreName);
    auto* Hits = Read(Graph, TEXT("HitsNeededToMine"), UTerrainMaterial::StaticClass(), Ore);
    auto* Count = TextValue(Graph, Hits, TEXT("Conv_IntToString"), TEXT("InInt"));
    Label = Append(Graph, Append(Graph, Label, TEXT("_hits-")), nullptr, Count);
    Label = SampleInterior(Graph, Label, Terrain, Surface, ShallowOffset, ELandscapeCellFilter::Filled);
    Label = SampleInterior(Graph, Label, Terrain, Surface, DeepOffset, ELandscapeCellFilter::Filled);
    Record(Graph, Exec, SaveClass, Label);
}

// Create a Blueprint in the probe namespace with a stock parent class.
UBlueprint* Create(const TCHAR* Path, UClass* Parent)
{
    return FKismetEditorUtilities::CreateBlueprint(Parent, CreatePackage(Path),
        FName(*FPackageName::GetLongPackageAssetName(Path)), BPTYPE_Normal,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("VeinMinerProbe"));
}

// Compile generated bytecode and save an editor asset ready to cook.
void Save(UBlueprint* BP, bool Tick = false)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::None, &Log);
    checkf(Log.NumErrors == 0 && BP->Status != BS_Error, TEXT("Could not compile %s"), *BP->GetPathName());
    if (Tick)
    {
        auto& TickSettings = CastChecked<AActor>(BP->GeneratedClass->GetDefaultObject())->PrimaryActorTick;
        TickSettings.bCanEverTick = true;
        TickSettings.bStartWithTickEnabled = true;
        TickSettings.TickInterval = SampleInterval;
    }
    auto* Package = BP->GetOutermost();
    FAssetRegistryModule::AssetCreated(BP);
    Package->MarkPackageDirty();
    check(UPackage::SavePackage(Package, BP, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
}

#include "VeinSettingsAuthor.inl"
#include "VeinHubAuthor.inl"
#include "VeinModeAuthor.inl"

// Author a stock CSG box whose only solid-to-empty transition matches one ore.
UClass* GenerateMask(const TCHAR* MaskPath, const TCHAR* OreName)
{
    const FString StockName = FString(TEXT("TM_")) + OreName;
    const FString StockPath = FString(TEXT("/Game/Landscape/Materials/")) + StockName;
    auto* StockPackage = CreatePackage(*StockPath);
    auto* StockAsset = FindObject<UTerrainMaterial>(StockPackage, *StockName);
    if (!StockAsset)
    {
        StockAsset = NewObject<UTerrainMaterial>(StockPackage, FName(*StockName), RF_Public | RF_Standalone);
        FAssetRegistryModule::AssetCreated(StockAsset);
        check(UPackage::SavePackage(StockPackage, StockAsset, RF_Public | RF_Standalone,
            *FPackageName::LongPackageNameToFilename(StockPath, FPackageName::GetAssetPackageExtension())));
    }
    auto* Mask = Create(MaskPath, ACSGBuilder::StaticClass());
    auto* SCS = Mask->SimpleConstructionScript;
    auto* Box = SCS->CreateNode(UCSGBoxComponent::StaticClass(), TEXT("OreOnlyBox"));
    auto* Template = CastChecked<UCSGBoxComponent>(Box->ComponentTemplate);
    Template->Properties.HalfSize = FVector(MaskHalfSize);
    Template->BaseProperties.Enabled = true;
    Template->Materials.IfEmpty.Result = EEmptyBinaryComb::Empty;
    Template->Materials.IfSolid.Result = EBinaryComb::Unchanged;
    auto& Pattern = Template->Materials.Patterns.AddDefaulted_GetRef();
    Pattern.PatternType = EPattern::Specific;
    Pattern.PatternMaterial = StockAsset;
    Pattern.ReplaceWith.Result = EBinaryComb::Empty;
    Box->SetParent(GetDefault<ACSGBuilder>()->CSGRoot);
    SCS->AddNode(Box);
    Save(Mask);
    return Mask->GeneratedClass;
}

// Derive both the asset and runtime material names from the same stock catalog.
FString GameplayMaskPath(const TCHAR* OreName)
{
    return FString(TEXT("/Game/VeinMiner/BP_Mask_")) + OreName;
}

// Generate the host diagnostic and its persistent receipts.
void Generate()
{
    auto* GoldMask = GenerateMask(GoldMaskPath, TEXT("Gold"));
    auto* Receipt = Create(ReceiptPath, USaveGame::StaticClass());
    Save(Receipt);
    auto* BP = Create(InitPath, AActor::StaticClass());
    FEdGraphPinType IntType;
    IntType.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ObservedCarves"), IntType));
    FEdGraphPinType BoolType;
    BoolType.PinCategory = K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CaptureAim"), BoolType));
    TopologyMembers(BP);
    ChainMembers(BP);
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    check(Graph);

    auto* Begin = Event(Graph, TEXT("ReceiveBeginPlay"));
    auto* Host = Out(Call(Graph, System::StaticClass(), TEXT("IsServer")));
    Record(Graph, When(Graph, Then(Begin), Host), Receipt->GeneratedClass,
        Append(Graph, nullptr, TEXT("VM_loaded")));

    auto* Tick = Event(Graph, TEXT("ReceiveTick"));
    auto* FindTerrain = Call(Graph, Game::StaticClass(), TEXT("GetActorOfClass"), When(Graph, Then(Tick), Host));
    GetDefault<K2>()->TrySetDefaultObject(*Pin(FindTerrain, TEXT("ActorClass")), ADeepCSGWorld::StaticClass());
    auto* CastTerrain = Node<UK2Node_DynamicCast>(Graph);
    CastTerrain->TargetType = ADeepCSGWorld::StaticClass();
    CastTerrain->SetPurity(true);
    CastTerrain->AllocateDefaultPins();
    Wire(Out(FindTerrain), CastTerrain->GetCastSourcePin());
    auto* Terrain = CastTerrain->GetCastResultPin();
    auto* Eligible = When(Graph, Then(FindTerrain), Valid(Graph, Terrain));
    auto* Both = Node<UK2Node_ExecutionSequence>(Graph);
    Both->AllocateDefaultPins();
    Both->AddInputPin();
    Both->AddInputPin();
    Both->AddInputPin();
    Wire(Eligible, Pin(Both, TEXT("execute")));
    RecordCarve(Graph, Both->GetThenPinGivenIndex(0), Terrain, Receipt->GeneratedClass);
    RecordAim(Graph, Both->GetThenPinGivenIndex(1), Terrain, Receipt->GeneratedClass);
    RunTopology(Graph, Both->GetThenPinGivenIndex(2), Terrain, Receipt->GeneratedClass);
    ConfirmBreak(Graph, Both->GetThenPinGivenIndex(3), Terrain, Receipt->GeneratedClass);
    RunChain(Graph, Both->GetThenPinGivenIndex(4), Terrain, {{GoldMaterialName, GoldMask}}, Receipt->GeneratedClass);
    Save(BP, true);
}

// Build a nonreplicated host worker that observes one guest and credits that guest's stock bag.
UClass* GenerateGuestSeat(const TArray<FVeinMask>& Ores)
{
    auto* BP = Create(CoopSeatPath, AActor::StaticClass());
    TopologyMembers(BP, true);
    ChainMembers(BP);
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("AimMaterialName"), MemberType(K2::PC_String)));
    MineralMembers(BP);
    StockCutMembers(BP);
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("GuestRemovalSeen"), MemberType(K2::PC_Boolean)));
    FEdGraphPinType Text;
    Text.PinCategory = K2::PC_String;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CoopLastLabel"), Text));
    FEdGraphPinType Counter;
    Counter.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ObservedCarves"), Counter));
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Tick = Event(Graph, TEXT("ReceiveTick"));
    auto* Owner = CoopCast(Graph, Out(Call(Graph, AActor::StaticClass(), TEXT("GetOwner"))), AFSDPlayerState::StaticClass());
    auto* Digger = Read(Graph, TEXT("PlayerCharacter"), AFSDPlayerState::StaticClass(), Owner);
    auto* FindTerrain = Call(Graph, Game::StaticClass(), TEXT("GetActorOfClass"), Then(Tick));
    GetDefault<K2>()->TrySetDefaultObject(*Pin(FindTerrain, TEXT("ActorClass")), ADeepCSGWorld::StaticClass());
    auto* Terrain = CoopCast(Graph, Out(FindTerrain), ADeepCSGWorld::StaticClass());
    auto* Ready = When(Graph, Then(FindTerrain), Valid(Graph, Terrain));
    auto* Update = Node<UK2Node_ExecutionSequence>(Graph);
    Update->AllocateDefaultPins();
    for (int32 Index = 0; Index < 3; ++Index) Update->AddInputPin();
    // If the guest leaves during a chain, release the overflow that was already mined.
    auto* Connected = Node<UK2Node_IfThenElse>(Graph);
    Connected->AllocateDefaultPins();
    Wire(Ready, Pin(Connected, TEXT("execute")));
    Wire(Valid(Graph, Owner), Pin(Connected, TEXT("Condition")));
    auto* Interrupted = When(Graph, Pin(Connected, TEXT("else")), Read(Graph, TEXT("ChainActive")));
    StoreLiteral(Graph, Interrupted, TEXT("ChainActive"), TEXT("false"));
    Wire(When(Graph, Then(Connected), Valid(Graph, Digger)), Pin(Update, TEXT("execute")));
    auto* Watch = When(Graph, Update->GetThenPinGivenIndex(0), Read(Graph, TEXT("ArmedForBreak")));
    RecordCarve(Graph, Watch, Terrain, nullptr, Digger);
    ConfirmBreak(Graph, Update->GetThenPinGivenIndex(1), Terrain, nullptr, true, true);
    RunChain(Graph, Update->GetThenPinGivenIndex(2), Terrain, Ores, nullptr, Digger);
    PrepareCoopSeat(Graph, Update->GetThenPinGivenIndex(3), Terrain, Owner, Digger, Ores);
    RunTopology(Graph, Update->GetThenPinGivenIndex(4), Terrain, nullptr, true);
    Save(BP, true);
    return BP->GeneratedClass;
}

// Author the stable host behavior and optionally add guest intent and settlement.
void GenerateGameplay(bool StockOnly, bool Coop)
{
    TArray<FVeinMask> Masks;
    for (const auto& Mineral : Minerals)
    {
        if (!StockOnly && StockExclusive(Mineral)) continue;
        const auto* OreName = Mineral.Ore;
        const FString Path = GameplayMaskPath(OreName);
        Masks.Add({FString(TEXT("TM_")) + OreName, StockOnly ? nullptr : GenerateMask(*Path, OreName), Mineral.Disabled});
    }
    auto* BP = Create(GameplayPath, AActor::StaticClass());
    TopologyMembers(BP, StockOnly);
    ChainMembers(BP);
    InputMembers(BP);
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("AimMaterialName"), MemberType(K2::PC_String)));
    MineralMembers(BP);
    if (StockOnly)
    {
        StockCutMembers(BP);
    }
    if (Coop)
    {
        CoopMembers(BP);
        check(FBlueprintEditorUtils::AddMemberVariable(BP, SettingsFields[3], MemberType(K2::PC_Boolean)));
        AddHubMember(BP);
        check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ModeBadge"),
            MemberType(K2::PC_Object, UUserWidget::StaticClass())));
    }
    auto* SeatClass = Coop ? GenerateGuestSeat(Masks) : nullptr;
    auto* SettingsClass = Coop ? GenerateSettingsSave() : nullptr;
    FEdGraphPinType IntType;
    IntType.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ObservedCarves"), IntType));
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Tick = Event(Graph, TEXT("ReceiveTick"));
    auto* Host = Out(Call(Graph, System::StaticClass(), TEXT("IsServer")));
    auto* FindTerrain = Call(Graph, Game::StaticClass(), TEXT("GetActorOfClass"), Coop ? Then(Tick) : When(Graph, Then(Tick), Host));
    GetDefault<K2>()->TrySetDefaultObject(*Pin(FindTerrain, TEXT("ActorClass")), ADeepCSGWorld::StaticClass());
    auto* CastTerrain = Node<UK2Node_DynamicCast>(Graph);
    CastTerrain->TargetType = ADeepCSGWorld::StaticClass();
    CastTerrain->SetPurity(true);
    CastTerrain->AllocateDefaultPins();
    Wire(Out(FindTerrain), CastTerrain->GetCastSourcePin());
    auto* Terrain = CastTerrain->GetCastResultPin();
    auto* Eligible = When(Graph, Then(FindTerrain), Valid(Graph, Terrain));
    if (Coop)
    {
        auto* LocalSteps = Node<UK2Node_ExecutionSequence>(Graph);
        LocalSteps->AllocateDefaultPins();
        Wire(Eligible, Pin(LocalSteps, TEXT("execute")));
        UpdateModeBadge(Graph, LocalSteps->GetThenPinGivenIndex(1), GenerateModeBadge());
        auto* NetSide = Node<UK2Node_IfThenElse>(Graph);
        NetSide->AllocateDefaultPins();
        Wire(LocalSteps->GetThenPinGivenIndex(0), Pin(NetSide, TEXT("execute")));
        Wire(Host, Pin(NetSide, TEXT("Condition")));
        UpdateCoopClient(Graph, Pin(NetSide, TEXT("else")), Terrain, Masks);
        auto* HostSteps = Node<UK2Node_ExecutionSequence>(Graph);
        HostSteps->AllocateDefaultPins();
        Wire(Then(NetSide), Pin(HostSteps, TEXT("execute")));
        UpdateCoopHost(Graph, HostSteps->GetThenPinGivenIndex(0), Terrain, SeatClass);
        Eligible = HostSteps->GetThenPinGivenIndex(1);
    }
    auto* Update = Node<UK2Node_ExecutionSequence>(Graph);
    Update->AllocateDefaultPins();
    Update->AddInputPin();
    Update->AddInputPin();
    Update->AddInputPin();
    Wire(StockOnly ? Eligible : AllowGameplay(Graph, Eligible), Pin(Update, TEXT("execute")));
    auto* Watch = When(Graph, Update->GetThenPinGivenIndex(0), Read(Graph, TEXT("ArmedForBreak")));
    RecordCarve(Graph, Watch, Terrain, nullptr);
    ConfirmBreak(Graph, Update->GetThenPinGivenIndex(1), Terrain, nullptr, StockOnly);
    auto* LocalMiner = StockOnly ? Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerPawn"))) : nullptr;
    RunChain(Graph, Update->GetThenPinGivenIndex(2), Terrain, Masks, nullptr, LocalMiner);
    UpdateGameplayInput(Graph, Update->GetThenPinGivenIndex(3), Terrain, Masks);
    RunTopology(Graph, Update->GetThenPinGivenIndex(4), Terrain, nullptr, StockOnly);
    if (Coop)
    {
        auto* Begin = Then(Event(Graph, TEXT("ReceiveBeginPlay")));
        auto* Startup = Node<UK2Node_ExecutionSequence>(Graph);
        Startup->AllocateDefaultPins();
        Wire(Begin, Pin(Startup, TEXT("execute")));
        ReadSettingsIntoCave(Graph, Startup->GetThenPinGivenIndex(0), SettingsClass, SeatClass);
        ReadSettingsIntoCave(Graph, Then(VeinCustomEvent(Graph, ReloadSettingsEvent)), SettingsClass, SeatClass);
        StartHubDiscovery(Graph, Startup->GetThenPinGivenIndex(1));

        auto* Cleanup = Node<UK2Node_ExecutionSequence>(Graph);
        Cleanup->AllocateDefaultPins();
        Wire(Then(Event(Graph, TEXT("ReceiveEndPlay"))), Pin(Cleanup, TEXT("execute")));
        ClearModeBadge(Graph, Cleanup->GetThenPinGivenIndex(0));
        auto* PC = CoopController(Graph);
        RestoreCoopLabel(Graph, Cleanup->GetThenPinGivenIndex(1), PC, CoopState(Graph, PC));
    }
    Save(BP, true);
    SaveGameplayDefaults(BP);
    if (Coop) GenerateHubAssets(BP->GeneratedClass, SettingsClass);
}

// Pass only the probe's owned assets to MINT's mod registry.
bool FilterRegistry(const FString& InputPath, const FString& OutputPath, bool Gameplay, bool StockOnly, bool Coop)
{
    TUniquePtr<FArchive> Input(IFileManager::Get().CreateFileReader(*InputPath));
    FAssetRegistryState State;
    if (!Input || !State.Load(*Input)) return false;
    TSet<FName> Packages;
    if (Gameplay)
    {
        Packages.Add(FName(GameplayPath));
        if (Coop)
            for (const auto* Path : {CoopSeatPath, SettingsSavePath, HubPagePath, HubRegistrarPath, RigInitPath, ModeBadgePath})
                Packages.Add(FName(Path));
        if (!StockOnly)
            for (const auto& Mineral : Minerals)
                if (!StockExclusive(Mineral)) Packages.Add(FName(*GameplayMaskPath(Mineral.Ore)));
    }
    else Packages = {FName(InitPath), FName(ReceiptPath), FName(GoldMaskPath)};
    FAssetRegistrySerializationOptions Options;
    Options.bSerializeAssetRegistry = true;
    Options.bSerializePackageData = true;
    State.PruneAssetData(Packages, {}, Options);
    for (const auto Package : Packages)
    {
        if (State.GetAssetsByPackageName(Package).Num() == 0) return false;
    }
    TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*OutputPath));
    return Output && State.Save(*Output, Options) && !Output->IsError();
}
}

// Run the Blueprint author or the registry filter in a fresh editor process.
int32 UVeinProbeAuthorCommandlet::Main(const FString& Params)
{
    FString Input;
    FString Output;
    const bool Coop = FParse::Param(*Params, TEXT("Coop"));
    const bool StockOnly = Coop || FParse::Param(*Params, TEXT("HostOnly"));
    const bool Gameplay = StockOnly || FParse::Param(*Params, TEXT("Gameplay"));
    if (FParse::Value(*Params, TEXT("RegistryInput="), Input))
    {
        return FParse::Value(*Params, TEXT("RegistryOutput="), Output) && FilterRegistry(Input, Output, Gameplay, StockOnly, Coop) ? 0 : 1;
    }
    if (Gameplay) GenerateGameplay(StockOnly, Coop);
    else Generate();
    UE_LOG(LogTemp, Display, TEXT("VEIN_MINER_PROBE_GENERATED"));
    return 0;
}
