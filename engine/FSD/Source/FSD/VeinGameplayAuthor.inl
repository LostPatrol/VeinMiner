// Author the host's activation state, temporary input redirect and pre-hit ore snapshot.

// Use the stock pickaxe's practical targeting range and an interior seed behind the hit.
constexpr TCHAR GameplayAimRange[] = TEXT("225.0");
constexpr TCHAR GameplaySeedOffset[] = TEXT("-8.0");
constexpr TCHAR AimChangeSquared[] = TEXT("400.0");

// Declare editable physical input, latch state and the exact bindings to restore.
void InputMembers(UBlueprint* BP)
{
    FEdGraphPinType Bool;
    Bool.PinCategory = K2::PC_Boolean;
    for (const auto* Name : {TEXT("ToggleActivation"), TEXT("ActivationLatched"), TEXT("InputRedirected"), TEXT("AddedMineBinding")})
    {
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Name, Bool));
    }
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("AllowMatchedGuests"), Bool));
    FEdGraphPinType Key;
    Key.PinCategory = K2::PC_Struct;
    Key.PinSubCategoryObject = TBaseStructure<FKey>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActivationKey"), Key));
    FEdGraphPinType Mapping;
    Mapping.PinCategory = K2::PC_Struct;
    Mapping.PinSubCategoryObject = FInputActionKeyMapping::StaticStruct();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LeftMineBinding"), Mapping));
    Mapping.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CurrentFireBindings"), Mapping));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SavedFireBindings"), Mapping));
    for (auto& Member : BP->NewVariables)
    {
        if (Member.VarName == TEXT("ActivationKey") || Member.VarName == TEXT("ToggleActivation") ||
            Member.VarName == TEXT("MaxChainCells") || Member.VarName == TEXT("AllowMatchedGuests"))
        {
            Member.PropertyFlags |= CPF_Config;
        }
    }
}

// Save the physical default key and the in-memory stock Mine mapping.
void SaveGameplayDefaults(UBlueprint* BP)
{
    UClass* Class = BP->GeneratedClass;
    auto* Defaults = CastChecked<AActor>(Class->GetDefaultObject());
    Defaults->PrimaryActorTick.TickInterval = 0.0f;
    auto* Key = FindFProperty<FStructProperty>(Class, TEXT("ActivationKey"));
    auto* Mapping = FindFProperty<FStructProperty>(Class, TEXT("LeftMineBinding"));
    *Key->ContainerPtrToValuePtr<FKey>(Defaults) = EKeys::Tilde;
    *Mapping->ContainerPtrToValuePtr<FInputActionKeyMapping>(Defaults) = FInputActionKeyMapping(TEXT("Mine"), EKeys::LeftMouseButton);
    auto* Package = BP->GetOutermost();
    Package->MarkPackageDirty();
    check(UPackage::SavePackage(Package, BP, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
}

// Resolve a typed foreach node for an action mapping array.
UK2Node_MacroInstance* ForEachMapping(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Array)
{
    auto* Macros = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
    auto** Definition = Macros->MacroGraphs.FindByPredicate([](const UEdGraph* Item) {
        return Item && Item->GetFName() == TEXT("ForEachLoop");
    });
    check(Definition);
    auto* Result = Node<UK2Node_MacroInstance>(Graph);
    Result->SetMacroGraph(*Definition);
    Result->AllocateDefaultPins();
    Wire(Exec, Pin(Result, TEXT("Exec")));
    Wire(Array, Pin(Result, TEXT("Array")));
    return Result;
}

// Get all current mappings for an original action before changing the input table.
UEdGraphPin* ActionMappings(UEdGraph* Graph, UEdGraphPin* Settings, const TCHAR* Name)
{
    auto* Query = Call(Graph, UInputSettings::StaticClass(), TEXT("GetActionMappingByName"), nullptr, Settings);
    Pin(Query, TEXT("InActionName"))->DefaultValue = Name;
    return Pin(Query, TEXT("OutMappings"));
}

// Apply a single mapping mutation and defer the key rebuild until the whole batch is done.
UEdGraphPin* EditMapping(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Settings, UEdGraphPin* Value,
    const TCHAR* Method)
{
    auto* Edit = Call(Graph, UInputSettings::StaticClass(), Method, Exec, Settings);
    Wire(Value, Pin(Edit, TEXT("KeyMapping")));
    Pin(Edit, TEXT("bForceRebuildKeymaps"))->DefaultValue = TEXT("false");
    return Then(Edit);
}

// Restore the original left-click fire mappings without saving any project input defaults.
void RestoreInput(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Settings)
{
    auto* Exit = Node<UK2Node_ExecutionSequence>(Graph);
    Exit->AllocateDefaultPins();
    Wire(Exec, Pin(Exit, TEXT("execute")));
    auto* Added = When(Graph, Exit->GetThenPinGivenIndex(0), Read(Graph, TEXT("AddedMineBinding")));
    EditMapping(Graph, Added, Settings, Read(Graph, TEXT("LeftMineBinding")), TEXT("RemoveActionMapping"));
    auto* Loop = ForEachMapping(Graph, Exit->GetThenPinGivenIndex(1), Read(Graph, TEXT("SavedFireBindings")));
    EditMapping(Graph, Pin(Loop, TEXT("LoopBody")), Settings, Pin(Loop, TEXT("Array Element")), TEXT("AddActionMapping"));
    auto* Rebuild = Call(Graph, UInputSettings::StaticClass(), TEXT("ForceRebuildKeymaps"), Pin(Loop, TEXT("Completed")), Settings);
    auto* Reset = StoreLiteral(Graph, Then(Rebuild), TEXT("AddedMineBinding"), TEXT("false"));
    StoreLiteral(Graph, Reset, TEXT("InputRedirected"), TEXT("false"));
}

// Preserve and temporarily remove only the actor's original left-button Fire mappings.
void RedirectInput(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Settings, UEdGraphPin* LeftButton)
{
    auto* Original = Store(Graph, Exec, TEXT("CurrentFireBindings"), ActionMappings(Graph, Settings, TEXT("Fire")));
    auto* Reset = VectorArray(Graph, TEXT("Array_Clear"), TEXT("SavedFireBindings"), Original);
    auto* Loop = ForEachMapping(Graph, Then(Reset), Read(Graph, TEXT("CurrentFireBindings")));
    auto* Mapping = Pin(Loop, TEXT("Array Element"));
    auto* Key = Break(Graph, FInputActionKeyMapping::StaticStruct(), Mapping);
    auto* Match = Call(Graph, UKismetInputLibrary::StaticClass(), TEXT("EqualEqual_KeyKey"));
    Wire(Pin(Key, TEXT("Key")), Pin(Match, TEXT("A")));
    Wire(LeftButton, Pin(Match, TEXT("B")));
    auto* Preserve = When(Graph, Pin(Loop, TEXT("LoopBody")), Out(Match));
    auto* Saved = VectorArray(Graph, TEXT("Array_AddUnique"), TEXT("SavedFireBindings"), Preserve);
    Wire(Mapping, Pin(Saved, TEXT("NewItem")));
    EditMapping(Graph, Then(Saved), Settings, Mapping, TEXT("RemoveActionMapping"));

    auto* Split = Node<UK2Node_ExecutionSequence>(Graph);
    Split->AllocateDefaultPins();
    Wire(Pin(Loop, TEXT("Completed")), Pin(Split, TEXT("execute")));
    auto* Contains = Call(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_Contains"));
    Wire(ActionMappings(Graph, Settings, TEXT("Mine")), Pin(Contains, TEXT("TargetArray")));
    auto* Mine = Read(Graph, TEXT("LeftMineBinding"));
    Wire(Mine, Pin(Contains, TEXT("ItemToFind")));
    auto* Missing = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Out(Contains), Pin(Missing, TEXT("A")));
    auto* Add = When(Graph, Split->GetThenPinGivenIndex(0), Out(Missing));
    auto* Insert = EditMapping(Graph, Add, Settings, Mine, TEXT("AddActionMapping"));
    StoreLiteral(Graph, Insert, TEXT("AddedMineBinding"), TEXT("true"));

    auto* Rebuild = Call(Graph, UInputSettings::StaticClass(), TEXT("ForceRebuildKeymaps"), Split->GetThenPinGivenIndex(1), Settings);
    StoreLiteral(Graph, Then(Rebuild), TEXT("InputRedirected"), TEXT("true"));
}

// Keep a custom physical key usable as either a held modifier or a session-only toggle.
UEdGraphPin* UpdateActivation(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* PC)
{
    auto* Key = Read(Graph, TEXT("ActivationKey"));
    auto* Press = Call(Graph, APlayerController::StaticClass(), TEXT("WasInputKeyJustPressed"), nullptr, PC);
    auto* Held = Call(Graph, APlayerController::StaticClass(), TEXT("IsInputKeyDown"), nullptr, PC);
    Wire(Key, Pin(Press, TEXT("Key")));
    Wire(Key, Pin(Held, TEXT("Key")));
    auto* Flip = Call(Graph, Math::StaticClass(), TEXT("NotEqual_BoolBool"));
    Wire(Out(Press), Pin(Flip, TEXT("A")));
    Wire(Read(Graph, TEXT("ActivationLatched")), Pin(Flip, TEXT("B")));
    auto* Toggle = Read(Graph, TEXT("ToggleActivation"));
    auto* HoldMode = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Toggle, Pin(HoldMode, TEXT("A")));
    auto* ToggleActive = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Toggle, Pin(ToggleActive, TEXT("A")));
    Wire(Out(Flip), Pin(ToggleActive, TEXT("B")));
    auto* HoldActive = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Out(HoldMode), Pin(HoldActive, TEXT("A")));
    Wire(Out(Held), Pin(HoldActive, TEXT("B")));
    auto* Pick = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(ToggleActive), Pin(Pick, TEXT("A")));
    Wire(Out(HoldActive), Pin(Pick, TEXT("B")));
    return Store(Graph, Exec, TEXT("ActivationLatched"), Out(Pick));
}

// Author a boolean test of whether the resolved stock material has a filter class.
UEdGraphPin* IsSupportedOre(UEdGraph* Graph, UEdGraphPin* Ore, const TArray<FVeinMask>& Masks)
{
    auto* Name = TextValue(Graph, Ore, TEXT("GetObjectName"), TEXT("Object"), System::StaticClass());
    UEdGraphPin* Supported = nullptr;
    for (const auto& Mask : Masks)
    {
        auto* Match = Call(Graph, Strings::StaticClass(), TEXT("EqualEqual_StrStr"));
        Wire(Name, Pin(Match, TEXT("A")));
        Pin(Match, TEXT("B"))->DefaultValue = Mask.Material;
        if (Supported)
        {
            auto* Either = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
            Wire(Supported, Pin(Either, TEXT("A")));
            Wire(Out(Match), Pin(Either, TEXT("B")));
            Supported = Out(Either);
        }
        else Supported = Out(Match);
    }
    return Supported;
}

// Capture a connected snapshot before the stock swing changes the terrain.
void PrepareVein(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, const TArray<FVeinMask>& Masks)
{
    auto* NoChain = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Read(Graph, TEXT("ChainActive")), Pin(NoChain, TEXT("A")));
    auto* NoRemovalPending = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Read(Graph, TEXT("AwaitingRemoval")), Pin(NoRemovalPending, TEXT("A")));
    auto* Idle = When(Graph, When(Graph, Exec, Out(NoChain)), Out(NoRemovalPending));
    auto* Camera = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerCameraManager")));
    auto* Eye = Out(Call(Graph, APlayerCameraManager::StaticClass(), TEXT("GetCameraLocation"), nullptr, Camera));
    auto* Rotation = Out(Call(Graph, APlayerCameraManager::StaticClass(), TEXT("GetCameraRotation"), nullptr, Camera));
    auto* Direction = Call(Graph, Math::StaticClass(), TEXT("GetForwardVector"));
    Wire(Rotation, Pin(Direction, TEXT("InRot")));
    auto* Raycast = Ray(Graph, Terrain, Eye, Out(Direction), GameplayAimRange, ELandscapeCellFilter::Filled);
    auto* Aim = When(Graph, When(Graph, Idle, Valid(Graph, Camera)), Out(Raycast));
    auto* Hit = Break(Graph, FCSGRaycastHitInfo::StaticStruct(), Pin(Raycast, TEXT("HitInfo")));
    auto* Ore = Material(Graph, Terrain, Pin(Hit, TEXT("Material")));
    auto* Eligible = When(Graph, When(Graph, Aim, Valid(Graph, Ore)), IsSupportedOre(Graph, Ore, Masks));
    auto* Offset = Call(Graph, Math::StaticClass(), TEXT("Multiply_VectorFloat"));
    Wire(Pin(Hit, TEXT("Normal")), Pin(Offset, TEXT("A")));
    Pin(Offset, TEXT("B"))->DefaultValue = GameplaySeedOffset;
    auto* Seed = AddPosition(Graph, Pin(Hit, TEXT("Position")), Out(Offset));
    auto* Distance = Call(Graph, Math::StaticClass(), TEXT("Vector_DistanceSquared"));
    Wire(Seed, Pin(Distance, TEXT("V1")));
    Wire(Read(Graph, TEXT("ScanSeed")), Pin(Distance, TEXT("V2")));
    auto* Near = Call(Graph, Math::StaticClass(), TEXT("LessEqual_FloatFloat"));
    Wire(Out(Distance), Pin(Near, TEXT("A")));
    Pin(Near, TEXT("B"))->DefaultValue = AimChangeSquared;
    auto* SameOre = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    Wire(Ore, Pin(SameOre, TEXT("A")));
    Wire(Read(Graph, TEXT("ScanOre")), Pin(SameOre, TEXT("B")));
    auto* SameSite = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Out(Near), Pin(SameSite, TEXT("A")));
    Wire(Out(SameOre), Pin(SameSite, TEXT("B")));
    auto* Prepared = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Out(SameSite), Pin(Prepared, TEXT("A")));
    Wire(Read(Graph, TEXT("ArmedForBreak")), Pin(Prepared, TEXT("B")));
    auto* New = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Out(Prepared), Pin(New, TEXT("A")));
    auto* ReadNew = When(Graph, Eligible, Out(New));
    auto* AssignSeed = Store(Graph, ReadNew, TEXT("ScanSeed"), Seed);
    auto* AssignOre = Store(Graph, AssignSeed, TEXT("ScanOre"), Ore);
    auto* Count = Break(Graph, FTerrainLateJoinData::StaticStruct(),
        Read(Graph, TEXT("LateJoinData"), ADeepCSGWorld::StaticClass(), Terrain));
    auto* Length = Call(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_Length"));
    Wire(Pin(Count, TEXT("PickAxe")), Pin(Length, TEXT("TargetArray")));
    auto* Observed = Store(Graph, AssignOre, TEXT("ObservedCarves"), Out(Length));
    auto* Arm = StoreLiteral(Graph, Observed, TEXT("ArmedForBreak"), TEXT("true"));
    StoreLiteral(Graph, Arm, TEXT("ScanRequested"), TEXT("true"));
}

// Apply or restore the left-button redirect and track the current vein only while active.
void UpdateGameplayInput(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, const TArray<FVeinMask>& Masks)
{
    auto* PC = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerController")));
    auto* Updated = UpdateActivation(Graph, When(Graph, Exec, Valid(Graph, PC)), PC);
    auto* Settings = Out(Call(Graph, UInputSettings::StaticClass(), TEXT("GetInputSettings")));
    auto* Mode = Node<UK2Node_IfThenElse>(Graph);
    Mode->AllocateDefaultPins();
    Wire(Updated, Pin(Mode, TEXT("execute")));
    Wire(Read(Graph, TEXT("ActivationLatched")), Pin(Mode, TEXT("Condition")));
    auto* Left = Pin(Break(Graph, FInputActionKeyMapping::StaticStruct(), Read(Graph, TEXT("LeftMineBinding"))), TEXT("Key"));
    auto* MouseHeld = Call(Graph, APlayerController::StaticClass(), TEXT("IsInputKeyDown"), nullptr, PC);
    Wire(Left, Pin(MouseHeld, TEXT("Key")));
    auto* Released = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Out(MouseHeld), Pin(Released, TEXT("A")));
    auto* NoActivation = StoreLiteral(Graph, Pin(Mode, TEXT("else")), TEXT("ArmedForBreak"), TEXT("false"));
    auto* Restore = When(Graph, When(Graph, NoActivation, Out(Released)), Read(Graph, TEXT("InputRedirected")));
    RestoreInput(Graph, Restore, Settings);

    auto* Steps = Node<UK2Node_ExecutionSequence>(Graph);
    Steps->AllocateDefaultPins();
    Wire(Then(Mode), Pin(Steps, TEXT("execute")));
    auto* NoRedirect = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Read(Graph, TEXT("InputRedirected")), Pin(NoRedirect, TEXT("A")));
    auto* Activate = When(Graph, When(Graph, Steps->GetThenPinGivenIndex(0), Out(Released)), Out(NoRedirect));
    RedirectInput(Graph, Activate, Settings, Left);
    PrepareVein(Graph, Steps->GetThenPinGivenIndex(1), Terrain, Masks);
}

// Cleanly return the local input table before a cave tears down.
void RestoreOnEndPlay(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Settings = Out(Call(Graph, UInputSettings::StaticClass(), TEXT("GetInputSettings")));
    RestoreInput(Graph, When(Graph, Exec, Read(Graph, TEXT("InputRedirected"))), Settings);
}

// Leave closed-lobby verification to the host because a stock peer cannot replay a custom CSG class.
UEdGraphPin* AllowGameplay(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* State = Out(Call(Graph, Game::StaticClass(), TEXT("GetGameState")));
    auto* Roster = Read(Graph, TEXT("PlayerArray"), AGameStateBase::StaticClass(), State);
    auto* Length = Call(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_Length"));
    Wire(Roster, Pin(Length, TEXT("TargetArray")));
    auto* Solo = Call(Graph, Math::StaticClass(), TEXT("LessEqual_IntInt"));
    Wire(Out(Length), Pin(Solo, TEXT("A")));
    Pin(Solo, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Eligible = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(Solo), Pin(Eligible, TEXT("A")));
    Wire(Read(Graph, TEXT("AllowMatchedGuests")), Pin(Eligible, TEXT("B")));
    auto* Branch = Node<UK2Node_IfThenElse>(Graph);
    Branch->AllocateDefaultPins();
    Wire(When(Graph, Exec, Valid(Graph, State)), Pin(Branch, TEXT("execute")));
    Wire(Out(Eligible), Pin(Branch, TEXT("Condition")));
    auto* Disarm = StoreLiteral(Graph, Pin(Branch, TEXT("else")), TEXT("ArmedForBreak"), TEXT("false"));
    auto* CancelRemoval = StoreLiteral(Graph, Disarm, TEXT("AwaitingRemoval"), TEXT("false"));
    auto* StopChain = StoreLiteral(Graph, CancelRemoval, TEXT("ChainActive"), TEXT("false"));
    auto* CancelScan = StoreLiteral(Graph, StopChain, TEXT("ScanRequested"), TEXT("false"));
    auto* ResetMode = StoreLiteral(Graph, CancelScan, TEXT("ActivationLatched"), TEXT("false"));
    RestoreOnEndPlay(Graph, ResetMode);
    return Then(Branch);
}
