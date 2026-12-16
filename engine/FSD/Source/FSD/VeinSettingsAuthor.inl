// Authors the local SaveGame and connects saved settings to the cave runtime.

// Keep the slot independent of DRG's character and progression saves.
constexpr TCHAR VeinSettingsSlot[] = TEXT("VeinMinerSettings");
constexpr TCHAR SettingsSavePath[] = TEXT("/Game/VeinMiner/SG_VeinMinerSettings");
constexpr TCHAR ReloadSettingsEvent[] = TEXT("ReloadVeinSettings");
// Reuse the runtime member names across the cave, save, and settings page.
constexpr const TCHAR* SettingsFields[] = {TEXT("ActivationKey"), TEXT("ToggleActivation"), TEXT("MaxChainCells"), TEXT("HideModeBadge"), TEXT("LargeVeins")};

// Build a reflected member type for a generated Blueprint.
FEdGraphPinType MemberType(FName Category, UObject* Type = nullptr)
{
    FEdGraphPinType Result;
    Result.PinCategory = Category;
    Result.PinSubCategoryObject = Type;
    return Result;
}

// Create a parameterless event callable from Blueprint or an actor timer.
UK2Node_CustomEvent* VeinCustomEvent(UEdGraph* Graph, const TCHAR* Name)
{
    auto* Result = Node<UK2Node_CustomEvent>(Graph);
    Result->CustomFunctionName = FName(Name);
    Result->AllocateDefaultPins();
    return Result;
}

// Execute either the success or the failure path of an operation.
UK2Node_IfThenElse* VeinBranch(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Condition)
{
    auto* Result = Node<UK2Node_IfThenElse>(Graph);
    Result->AllocateDefaultPins();
    Wire(Exec, Pin(Result, TEXT("execute")));
    Wire(Condition, Pin(Result, TEXT("Condition")));
    return Result;
}

// Populate a generated SaveGame instance without writing its class defaults.
UEdGraphPin* WriteSetting(UEdGraph* Graph, UEdGraphPin* Exec, UClass* SaveClass, UEdGraphPin* SaveObject,
    const TCHAR* Name, UEdGraphPin* Value)
{
    auto* Set = Node<UK2Node_VariableSet>(Graph);
    Set->VariableReference.SetExternalMember(FName(Name), SaveClass);
    Set->AllocateDefaultPins();
    Wire(Exec, Pin(Set, TEXT("execute")));
    Wire(SaveObject, Pin(Set, TEXT("self")));
    Wire(Value, Pin(Set, Name));
    return Then(Set);
}

void MineralMembers(UBlueprint* BP)
{
    for (const auto& Mineral : Minerals)
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Mineral.Disabled, MemberType(K2::PC_Boolean)));
}

// Cook the user preferences as a stock USaveGame subclass.
UClass* GenerateSettingsSave()
{
    auto* BP = Create(SettingsSavePath, USaveGame::StaticClass());
    check(FBlueprintEditorUtils::AddMemberVariable(BP, SettingsFields[0], MemberType(K2::PC_Struct, TBaseStructure<FKey>::Get())));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, SettingsFields[1], MemberType(K2::PC_Boolean)));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, SettingsFields[2], MemberType(K2::PC_Int)));
    // Older saves omit this opt-out flag, so their badge stays visible.
    check(FBlueprintEditorUtils::AddMemberVariable(BP, SettingsFields[3], MemberType(K2::PC_Boolean)));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, SettingsFields[4], MemberType(K2::PC_Boolean)));
    MineralMembers(BP);
    for (auto& Field : BP->NewVariables) Field.PropertyFlags |= CPF_SaveGame;
    Save(BP);
    return BP->GeneratedClass;
}

// Load the same local profile in the rig, cave, host and guest processes.
UEdGraphPin* LoadVeinSettings(UEdGraph* Graph, UEdGraphPin* Exec, UClass* SaveClass, UEdGraphPin*& Next)
{
    auto* Load = Call(Graph, Game::StaticClass(), TEXT("LoadGameFromSlot"), Exec);
    Pin(Load, TEXT("SlotName"))->DefaultValue = VeinSettingsSlot;
    Next = Then(Load);
    return CoopCast(Graph, Out(Load), SaveClass);
}

// Apply preferences to the current player and propagate the cap to existing authority workers.
void ReadSettingsIntoCave(UEdGraph* Graph, UEdGraphPin* Exec, UClass* SaveClass, UClass* SeatClass)
{
    UEdGraphPin* Next = nullptr;
    auto* Saved = LoadVeinSettings(Graph, Exec, SaveClass, Next);
    auto* Apply = When(Graph, Next, Valid(Graph, Saved));
    for (const auto* Field : SettingsFields)
        Apply = Store(Graph, Apply, Field, Read(Graph, Field, SaveClass, Saved));

    for (const auto& Mineral : Minerals)
        Apply = Store(Graph, Apply, Mineral.Disabled, Read(Graph, Mineral.Disabled, SaveClass, Saved));

    // Applying settings never turns on chain mining by itself.
    Apply = StoreLiteral(Graph, Apply, TEXT("ActivationLatched"), TEXT("false"));
    Apply = StoreLiteral(Graph, Apply, TEXT("ArmedForBreak"), TEXT("false"));
    auto* Host = Out(Call(Graph, System::StaticClass(), TEXT("IsServer")));
    auto* Find = Call(Graph, Game::StaticClass(), TEXT("GetAllActorsOfClass"), When(Graph, Apply, Host));
    Pin(Find, TEXT("ActorClass"))->DefaultObject = SeatClass;
    auto* Workers = ForEachMapping(Graph, Then(Find), Pin(Find, TEXT("OutActors")));
    SetGuestChainLimit(Graph, Pin(Workers, TEXT("LoopBody")), Pin(Workers, TEXT("Array Element")), SeatClass);
}
