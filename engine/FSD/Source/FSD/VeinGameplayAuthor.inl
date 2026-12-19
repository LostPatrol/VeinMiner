// Author local activation and pre-hit ore tracking without modifying the player's bindings.

// Use the stock pickaxe's practical targeting range and an interior seed behind the hit.
constexpr TCHAR GameplayAimRange[] = TEXT("300.0");
constexpr TCHAR GameplaySeedOffset[] = TEXT("-8.0");
constexpr TCHAR AimChangeSquared[] = TEXT("400.0");

// Keep the activation preference separate from the current mission state.
void InputMembers(UBlueprint* BP)
{
    FEdGraphPinType Bool;
    Bool.PinCategory = K2::PC_Boolean;
    for (const auto* Name : {TEXT("ToggleActivation"), TEXT("ActivationLatched")})
    {
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Name, Bool));
    }
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("AllowMatchedGuests"), Bool));
    FEdGraphPinType Key;
    Key.PinCategory = K2::PC_Struct;
    Key.PinSubCategoryObject = TBaseStructure<FKey>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ActivationKey"), Key));
    for (auto& Member : BP->NewVariables)
    {
        if (Member.VarName == TEXT("ActivationKey") || Member.VarName == TEXT("ToggleActivation") ||
            Member.VarName == TEXT("MaxChainCells") || Member.VarName == TEXT("LargeVeins") ||
             Member.VarName == TEXT("AllowMatchedGuests"))
        {
            Member.PropertyFlags |= CPF_Config;
        }
    }
}

// Save the physical default key without changing the stock Mine action.
void SaveGameplayDefaults(UBlueprint* BP)
{
    UClass* Class = BP->GeneratedClass;
    auto* Defaults = CastChecked<AActor>(Class->GetDefaultObject());
    Defaults->PrimaryActorTick.TickInterval = 0.0f;
    auto* Key = FindFProperty<FStructProperty>(Class, TEXT("ActivationKey"));
    *Key->ContainerPtrToValuePtr<FKey>(Defaults) = EKeys::Tilde;
    auto* Package = BP->GetOutermost();
    Package->MarkPackageDirty();
    check(UPackage::SavePackage(Package, BP, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension())));
}

// Resolve a typed foreach node for a Blueprint array.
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

// Reject disabled targets before scanning. Leave transient misses alone while a native swing resolves.
UEdGraphPin* EligibleMineral(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Ore,
    const TArray<FVeinMask>& Masks, UEdGraphPin*& Rejected)
{
    // Cache the resolved name so both tests share one terrain query.
    auto* Resolve = TextValue(Graph, Ore, TEXT("GetObjectName"), TEXT("Object"), System::StaticClass());
    Exec = Store(Graph, Exec, TEXT("AimMaterialName"), Resolve);
    auto* Name = Read(Graph, TEXT("AimMaterialName"));
    UEdGraphPin* Supported = nullptr;
    UEdGraphPin* Disabled = nullptr;
    auto Either = [&](UEdGraphPin* Previous, UEdGraphPin* Value) {
        if (!Previous) return Value;
        auto* Combine = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
        Wire(Previous, Pin(Combine, TEXT("A")));
        Wire(Value, Pin(Combine, TEXT("B")));
        return Out(Combine);
    };
    for (const auto& Mask : Masks)
    {
        auto* Match = Call(Graph, Strings::StaticClass(), TEXT("EqualEqual_StrStr"));
        Wire(Name, Pin(Match, TEXT("A")));
        Pin(Match, TEXT("B"))->DefaultValue = Mask.Material;
        Supported = Either(Supported, Out(Match));
        auto* Skip = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
        Wire(Out(Match), Pin(Skip, TEXT("A")));
        Wire(Read(Graph, Mask.Disabled), Pin(Skip, TEXT("B")));
        Disabled = Either(Disabled, Out(Skip));
    }
    auto* Blocked = When(Graph, When(Graph, Exec, Supported), Disabled);
    Rejected = StoreLiteral(Graph, Blocked, TEXT("ArmedForBreak"), TEXT("false"));
    return Pin(Blocked->GetOwningNode(), TEXT("else"));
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
    UEdGraphPin* Rejected = nullptr;
    auto* Eligible = EligibleMineral(Graph, When(Graph, Aim, Valid(Graph, Ore)), Ore, Masks, Rejected);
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

// Observe native pickaxe operations only. Leave fire and mining bound exactly as configured.
void UpdateGameplayInput(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, const TArray<FVeinMask>& Masks)
{
    auto* PC = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerController")));
    auto* Updated = UpdateActivation(Graph, When(Graph, Exec, Valid(Graph, PC)), PC);
    auto* Mode = Node<UK2Node_IfThenElse>(Graph);
    Mode->AllocateDefaultPins();
    Wire(Updated, Pin(Mode, TEXT("execute")));
    Wire(Read(Graph, TEXT("ActivationLatched")), Pin(Mode, TEXT("Condition")));
    StoreLiteral(Graph, Pin(Mode, TEXT("else")), TEXT("ArmedForBreak"), TEXT("false"));
    PrepareVein(Graph, Then(Mode), Terrain, Masks);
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
    StoreLiteral(Graph, CancelScan, TEXT("ActivationLatched"), TEXT("false"));
    return Then(Branch);
}
