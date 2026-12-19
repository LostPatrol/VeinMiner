// Exchange optional co-op intent using stock player state. Workers exist only on the host.

// Use the generation label after cave generation, preserving its original fraction and text.
constexpr TCHAR CoopBeacon[] = TEXT("Vein Miner co-op v1");
constexpr TCHAR CoopAimPrefix[] = TEXT("Vein Miner aim v1 ");
// Validate an interior aim against the remote pawn before accepting its native break.
// The 300 cm ray starts at the camera. Allow for eye height and the 8 cm
// interior offset when measuring from the pawn. A real nearby dig is still required.
constexpr TCHAR CoopReachSquared[] = TEXT("140625.0"); // 375 cm

// Cast an engine object through its original runtime type.
UEdGraphPin* CoopCast(UEdGraph* Graph, UEdGraphPin* Object, UClass* Type)
{
    auto* Cast = Node<UK2Node_DynamicCast>(Graph);
    Cast->TargetType = Type;
    Cast->SetPurity(true);
    Cast->AllocateDefaultPins();
    Wire(Object, Cast->GetCastSourcePin());
    return Cast->GetCastResultPin();
}

// Track the local stock label and the server-side workers already created for connected players.
void CoopMembers(UBlueprint* BP)
{
    FEdGraphPinType Text;
    Text.PinCategory = K2::PC_String;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SavedGenerationLabel"), Text));
    FEdGraphPinType Flag;
    Flag.PinCategory = K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CoopLabelActive"), Flag));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CoopHostVisible"), Flag));
    FEdGraphPinType Seconds;
    Seconds.PinCategory = K2::PC_Float;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("NextBeaconCheck"), Seconds));
    FEdGraphPinType Roster;
    Roster.PinCategory = K2::PC_Object;
    Roster.PinSubCategoryObject = APlayerState::StaticClass();
    Roster.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CoopRegistered"), Roster));
}

// Resolve the stock controller and state owned by this machine.
UEdGraphPin* CoopController(UEdGraph* Graph)
{
    return CoopCast(Graph, Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerController"))), AFSDPlayerController::StaticClass());
}

// Obtain the player's stock replicated mission state.
UEdGraphPin* CoopState(UEdGraph* Graph, UEdGraphPin* Controller)
{
    return CoopCast(Graph, Read(Graph, TEXT("PlayerState"), AController::StaticClass(), Controller), AFSDPlayerState::StaticClass());
}

// Send a stock status update while preserving the player's generation fraction.
UEdGraphPin* CoopSend(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* PC, UEdGraphPin* State,
    UEdGraphPin* Label, const TCHAR* Literal = nullptr)
{
    auto* Send = Call(Graph, AFSDPlayerController::StaticClass(), TEXT("Server_SetGenerationStatus"), Exec, PC);
    Wire(Read(Graph, TEXT("FractionLevelGenerated"), AFSDPlayerState::StaticClass(), State), Pin(Send, TEXT("Fraction")));
    if (Label) Wire(Label, Pin(Send, TEXT("Status")));
    else Pin(Send, TEXT("Status"))->DefaultValue = Literal;
    return Then(Send);
}

// Restore the saved stock label when leaving the optional protocol or mining mode.
void RestoreCoopLabel(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* PC, UEdGraphPin* State)
{
    auto* Published = When(Graph, Exec, Read(Graph, TEXT("CoopLabelActive")));
    auto* Ready = When(Graph, When(Graph, Published, Valid(Graph, PC)), Valid(Graph, State));
    auto* Send = CoopSend(Graph, Ready, PC, State, Read(Graph, TEXT("SavedGenerationLabel")));
    StoreLiteral(Graph, Send, TEXT("CoopLabelActive"), TEXT("false"));
}

// Save the old label only when the first Vein Miner label is published.
UEdGraphPin* PublishCoopLabel(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* PC, UEdGraphPin* State,
    UEdGraphPin* Label, const TCHAR* Literal = nullptr)
{
    auto* Sequence = Node<UK2Node_ExecutionSequence>(Graph);
    Sequence->AllocateDefaultPins();
    Wire(Exec, Pin(Sequence, TEXT("execute")));
    auto* Fresh = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Read(Graph, TEXT("CoopLabelActive")), Pin(Fresh, TEXT("A")));
    auto* Save = When(Graph, Sequence->GetThenPinGivenIndex(0), Out(Fresh));
    Store(Graph, Save, TEXT("SavedGenerationLabel"), Read(Graph, TEXT("LevelGenerationState"), AFSDPlayerState::StaticClass(), State));
    auto* Send = CoopSend(Graph, Sequence->GetThenPinGivenIndex(1), PC, State, Label, Literal);
    return StoreLiteral(Graph, Send, TEXT("CoopLabelActive"), TEXT("true"));
}

// Read the small active mission roster through stock game state.
UK2Node_MacroInstance* CoopRoster(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* State = Out(Call(Graph, Game::StaticClass(), TEXT("GetGameState")));
    auto* Roster = Read(Graph, TEXT("PlayerArray"), AGameStateBase::StaticClass(), State);
    return ForEachMapping(Graph, When(Graph, Exec, Valid(Graph, State)), Roster);
}

// Recognize the optional guest request prefix on its own server-side player state.
UEdGraphPin* HasCoopIntent(UEdGraph* Graph, UEdGraphPin* Label)
{
    auto* Prefix = Call(Graph, Strings::StaticClass(), TEXT("StartsWith"));
    Wire(Label, Pin(Prefix, TEXT("SourceString")));
    Pin(Prefix, TEXT("InPrefix"))->DefaultValue = CoopAimPrefix;
    return Out(Prefix);
}

// Apply the current host policy to a newly spawned or existing guest worker.
UEdGraphPin* SetGuestChainLimit(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Worker, UClass* SeatClass)
{
    auto Assign = [&](const TCHAR* Name, UEdGraphPin* Value)
    {
        auto* Configure = Node<UK2Node_VariableSet>(Graph);
        Configure->VariableReference.SetExternalMember(FName(Name), SeatClass);
        Configure->AllocateDefaultPins();
        Wire(Exec, Pin(Configure, TEXT("execute")));
        Wire(CoopCast(Graph, Worker, SeatClass), Pin(Configure, TEXT("self")));
        Wire(Value, Pin(Configure, Name));
        Exec = Then(Configure);
    };
    for (const auto* Name : {TEXT("MaxChainCells"), TEXT("LargeVeins")}) Assign(Name, Read(Graph, Name));
    for (const auto& Mineral : Minerals) Assign(Mineral.Disabled, Read(Graph, Mineral.Disabled));
    // An already aimed guest must be re-evaluated under the new host policy.
    Assign(TEXT("ArmedForBreak"), Out(Call(Graph, System::StaticClass(), TEXT("MakeLiteralBool"))));
    Assign(TEXT("CoopLastLabel"), Out(Call(Graph, System::StaticClass(), TEXT("MakeLiteralString"))));
    return Exec;
}

// Advertise support and create local workers only for seats that actually request mining.
void UpdateCoopHost(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UClass* SeatClass)
{
    auto* Complete = Out(Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("InitialGenerationDone"), nullptr, Terrain));
    auto* PC = CoopController(Graph);
    auto* Own = CoopState(Graph, PC);
    auto* Ready = When(Graph, When(Graph, When(Graph, Exec, Complete), Valid(Graph, PC)), Valid(Graph, Own));
    auto* Queue = Node<UK2Node_ExecutionSequence>(Graph);
    Queue->AllocateDefaultPins();
    Wire(Ready, Pin(Queue, TEXT("execute")));
    // The stock status can return to its pre-advertisement value while this
    // actor is still alive. The local flag only tells us we saved the original.
    // Check once per second, leaving unrelated nonempty statuses alone.
    auto* Now = Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds")));
    auto* Due = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_FloatFloat"));
    Wire(Now, Pin(Due, TEXT("A")));
    Wire(Read(Graph, TEXT("NextBeaconCheck")), Pin(Due, TEXT("B")));
    auto* Later = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(Later, TEXT("A")));
    Pin(Later, TEXT("B"))->DefaultValue = TEXT("1.0");
    auto* Check = Store(Graph, When(Graph, Queue->GetThenPinGivenIndex(0), Out(Due)),
        TEXT("NextBeaconCheck"), Out(Later));
    auto* Current = Read(Graph, TEXT("LevelGenerationState"), AFSDPlayerState::StaticClass(), Own);
    auto* Absent = Call(Graph, Strings::StaticClass(), TEXT("NotEqual_StrStr"));
    Wire(Current, Pin(Absent, TEXT("A")));
    Pin(Absent, TEXT("B"))->DefaultValue = CoopBeacon;
    auto* Restored = Call(Graph, Strings::StaticClass(), TEXT("EqualEqual_StrStr"));
    Wire(Current, Pin(Restored, TEXT("A")));
    Wire(Read(Graph, TEXT("SavedGenerationLabel")), Pin(Restored, TEXT("B")));
    auto* Empty = Call(Graph, Strings::StaticClass(), TEXT("EqualEqual_StrStr"));
    Wire(Current, Pin(Empty, TEXT("A")));
    auto* Available = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(Restored), Pin(Available, TEXT("A")));
    Wire(Out(Empty), Pin(Available, TEXT("B")));
    auto* Unpublished = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Read(Graph, TEXT("CoopLabelActive")), Pin(Unpublished, TEXT("A")));
    auto* Advertise = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(Unpublished), Pin(Advertise, TEXT("A")));
    Wire(Out(Available), Pin(Advertise, TEXT("B")));
    PublishCoopLabel(Graph, When(Graph, When(Graph, Check, Out(Absent)), Out(Advertise)), PC, Own, nullptr, CoopBeacon);

    auto* Loop = CoopRoster(Graph, Queue->GetThenPinGivenIndex(1));
    auto* Seat = Pin(Loop, TEXT("Array Element"));
    auto* Native = CoopCast(Graph, Seat, AFSDPlayerState::StaticClass());
    auto* Label = Read(Graph, TEXT("LevelGenerationState"), AFSDPlayerState::StaticClass(), Native);
    auto* Contains = VectorArray(Graph, TEXT("Array_Contains"), TEXT("CoopRegistered"));
    Wire(Seat, Pin(Contains, TEXT("ItemToFind")));
    auto* Missing = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Out(Contains), Pin(Missing, TEXT("A")));
    auto* Join = When(Graph, When(Graph, When(Graph, Pin(Loop, TEXT("LoopBody")), Valid(Graph, Native)),
        Out(Missing)), HasCoopIntent(Graph, Label));
    auto* Transform = Out(Call(Graph, Math::StaticClass(), TEXT("MakeTransform")));
    auto* Spawn = Call(Graph, Game::StaticClass(), TEXT("BeginDeferredActorSpawnFromClass"), Join);
    GetDefault<K2>()->TrySetDefaultObject(*Pin(Spawn, TEXT("ActorClass")), SeatClass);
    Wire(Seat, Pin(Spawn, TEXT("Owner")));
    Wire(Transform, Pin(Spawn, TEXT("SpawnTransform")));
    Pin(Spawn, TEXT("CollisionHandlingOverride"))->DefaultValue = TEXT("AlwaysSpawn");
    auto* Finish = Call(Graph, Game::StaticClass(), TEXT("FinishSpawningActor"), When(Graph, Then(Spawn), Valid(Graph, Out(Spawn))));
    Wire(Out(Spawn), Pin(Finish, TEXT("Actor")));
    Wire(Transform, Pin(Finish, TEXT("SpawnTransform")));
    auto* Configured = SetGuestChainLimit(Graph, Then(Finish), Out(Finish), SeatClass);
    auto* Remember = VectorArray(Graph, TEXT("Array_AddUnique"), TEXT("CoopRegistered"), Configured);
    Wire(Seat, Pin(Remember, TEXT("NewItem")));
}

// Only send mining intent to a compatible host.
void UpdateCoopClient(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, const TArray<FVeinMask>& Ores)
{
    auto* PC = CoopController(Graph);
    auto* Own = CoopState(Graph, PC);
    auto* Ready = When(Graph, When(Graph, Exec, Valid(Graph, PC)), Valid(Graph, Own));
    auto* Loop = CoopRoster(Graph, StoreLiteral(Graph, Ready, TEXT("CoopHostVisible"), TEXT("false")));
    auto* Native = CoopCast(Graph, Pin(Loop, TEXT("Array Element")), AFSDPlayerState::StaticClass());
    auto* Match = Call(Graph, Strings::StaticClass(), TEXT("EqualEqual_StrStr"));
    Wire(Read(Graph, TEXT("LevelGenerationState"), AFSDPlayerState::StaticClass(), Native), Pin(Match, TEXT("A")));
    Pin(Match, TEXT("B"))->DefaultValue = CoopBeacon;
    StoreLiteral(Graph, When(Graph, When(Graph, Pin(Loop, TEXT("LoopBody")), Valid(Graph, Native)), Out(Match)),
        TEXT("CoopHostVisible"), TEXT("true"));

    auto* Connected = Node<UK2Node_IfThenElse>(Graph);
    Connected->AllocateDefaultPins();
    Wire(Pin(Loop, TEXT("Completed")), Pin(Connected, TEXT("execute")));
    Wire(Read(Graph, TEXT("CoopHostVisible")), Pin(Connected, TEXT("Condition")));
    auto* Off = StoreLiteral(Graph, Pin(Connected, TEXT("else")), TEXT("ActivationLatched"), TEXT("false"));
    RestoreCoopLabel(Graph, StoreLiteral(Graph, Off, TEXT("ArmedForBreak"), TEXT("false")), PC, Own);

    auto* Steps = Node<UK2Node_ExecutionSequence>(Graph);
    Steps->AllocateDefaultPins();
    Wire(Then(Connected), Pin(Steps, TEXT("execute")));
    UpdateGameplayInput(Graph, Steps->GetThenPinGivenIndex(0), Terrain, Ores);
    auto* Active = Node<UK2Node_IfThenElse>(Graph);
    Active->AllocateDefaultPins();
    Wire(Steps->GetThenPinGivenIndex(1), Pin(Active, TEXT("execute")));
    Wire(Read(Graph, TEXT("ArmedForBreak")), Pin(Active, TEXT("Condition")));
    RestoreCoopLabel(Graph, Pin(Active, TEXT("else")), PC, Own);
    auto* Requested = When(Graph, Then(Active), Read(Graph, TEXT("ScanRequested")));
    auto* Reset = StoreLiteral(Graph, Requested, TEXT("ScanRequested"), TEXT("false"));
    auto* Target = TextValue(Graph, Read(Graph, TEXT("ScanSeed")), TEXT("Conv_VectorToString"), TEXT("InVec"));
    PublishCoopLabel(Graph, Reset, PC, Own, Append(Graph, nullptr, CoopAimPrefix, Target));
}

// Accept one new nearby aim from the worker's own player and capture the server's pre-break ore.
void PrepareCoopSeat(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* State,
    UEdGraphPin* Pawn, const TArray<FVeinMask>& Ores)
{
    auto* Busy = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Read(Graph, TEXT("ChainActive")), Pin(Busy, TEXT("A")));
    Wire(Read(Graph, TEXT("AwaitingRemoval")), Pin(Busy, TEXT("B")));
    auto* Idle = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Out(Busy), Pin(Idle, TEXT("A")));
    auto* Label = Read(Graph, TEXT("LevelGenerationState"), AFSDPlayerState::StaticClass(), State);
    auto* Changed = Call(Graph, Strings::StaticClass(), TEXT("NotEqual_StrStr"));
    Wire(Label, Pin(Changed, TEXT("A")));
    Wire(Read(Graph, TEXT("CoopLastLabel")), Pin(Changed, TEXT("B")));
    auto* New = When(Graph, When(Graph, Exec, Out(Idle)), Out(Changed));
    auto* Intent = Node<UK2Node_IfThenElse>(Graph);
    Intent->AllocateDefaultPins();
    Wire(New, Pin(Intent, TEXT("execute")));
    Wire(HasCoopIntent(Graph, Label), Pin(Intent, TEXT("Condition")));
    auto* Disarm = StoreLiteral(Graph, Pin(Intent, TEXT("else")), TEXT("ArmedForBreak"), TEXT("false"));
    Store(Graph, Disarm, TEXT("CoopLastLabel"), Label);
    auto* Tail = Call(Graph, Strings::StaticClass(), TEXT("RightChop"));
    Wire(Label, Pin(Tail, TEXT("SourceString")));
    Pin(Tail, TEXT("Count"))->DefaultValue = FString::FromInt(UE_ARRAY_COUNT(CoopAimPrefix) - 1);
    auto* Parse = Call(Graph, Strings::StaticClass(), TEXT("Conv_StringToVector"));
    Wire(Out(Tail), Pin(Parse, TEXT("InString")));
    auto* Position = Pin(Parse, TEXT("OutConvertedVector"));
    auto* Distance = Call(Graph, Math::StaticClass(), TEXT("Vector_DistanceSquared"));
    Wire(Position, Pin(Distance, TEXT("V1")));
    Wire(Out(Call(Graph, AActor::StaticClass(), TEXT("K2_GetActorLocation"), nullptr, Pawn)), Pin(Distance, TEXT("V2")));
    auto* Close = Call(Graph, Math::StaticClass(), TEXT("LessEqual_FloatFloat"));
    Wire(Out(Distance), Pin(Close, TEXT("A")));
    Pin(Close, TEXT("B"))->DefaultValue = CoopReachSquared;
    auto* Near = When(Graph, When(Graph, Then(Intent), Pin(Parse, TEXT("OutIsValid"))), Out(Close));
    auto* Axis = Call(Graph, Math::StaticClass(), TEXT("MakeVector"));
    Pin(Axis, TEXT("X"))->DefaultValue = TEXT("1.0");
    auto* RayResult = Ray(Graph, Terrain, Position, Out(Axis), PointRayLength, ELandscapeCellFilter::Any);
    auto* Hit = Break(Graph, FCSGRaycastHitInfo::StaticStruct(), Pin(RayResult, TEXT("HitInfo")));
    auto* Ore = Material(Graph, Terrain, Pin(Hit, TEXT("Material")));
    UEdGraphPin* Rejected = nullptr;
    auto* ValidHit = When(Graph, When(Graph, Near, Out(RayResult)), Valid(Graph, Ore));
    auto* Target = EligibleMineral(Graph, ValidHit, Ore, Ores, Rejected);
    Store(Graph, Rejected, TEXT("CoopLastLabel"), Label);
    // Keep the last valid snapshot until the new aim resolves or the guest releases the mode.
    auto* Accepted = Store(Graph, Target, TEXT("CoopLastLabel"), Label);
    auto* Seed = Store(Graph, Accepted, TEXT("ScanSeed"), Position);
    auto* Save = Store(Graph, Seed, TEXT("ScanOre"), Ore);
    auto* Picks = Break(Graph, FTerrainLateJoinData::StaticStruct(), Read(Graph, TEXT("LateJoinData"), ADeepCSGWorld::StaticClass(), Terrain));
    auto* Count = Call(Graph, UKismetArrayLibrary::StaticClass(), TEXT("Array_Length"));
    Wire(Pin(Picks, TEXT("PickAxe")), Pin(Count, TEXT("TargetArray")));
    auto* Observe = Store(Graph, Save, TEXT("ObservedCarves"), Out(Count));
    auto* Arm = StoreLiteral(Graph, Observe, TEXT("ArmedForBreak"), TEXT("true"));
    StoreLiteral(Graph, Arm, TEXT("ScanRequested"), TEXT("true"));
}
