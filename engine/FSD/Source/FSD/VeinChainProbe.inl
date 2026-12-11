// Test the host's native break gate and advance a masked CSG work queue over successive ticks.

// Match a previously scanned surface without reacting to an unrelated nearby pickaxe swing.
constexpr TCHAR BreakDistanceSquared[] = TEXT("625.0");
// Terrain may commit after the native pickaxe operation first enters the array.
constexpr TCHAR RemovalConfirmationSeconds[] = TEXT("0.6");
// Scale the 128 cm authoring box to overlap adjacent 28 cm sample cells by four centimeters.
constexpr TCHAR ChainScale[] = TEXT("0.25,0.25,0.25");
// Only the mask's stock material may be removed by this diagnostic queue.
constexpr TCHAR GoldMaterialName[] = TEXT("TM_Gold");

// Bind one stock material identity to its authored CSG class.
struct FVeinMask
{
    FString Material;
    UClass* Class;
};

// Expose the arm switch and preserve the queue cursor between host ticks.
void ChainMembers(UBlueprint* BP)
{
    FEdGraphPinType Flag;
    Flag.PinCategory = K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ArmedForBreak"), Flag));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ChainActive"), Flag));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("AwaitingRemoval"), Flag));
    FEdGraphPinType Counter;
    Counter.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ChainCursor"), Counter));
    FEdGraphPinType Seconds;
    Seconds.PinCategory = K2::PC_Float;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RemovalDeadline"), Seconds));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("NextCarveAt"), Seconds));
}

// Keep the snapshot for a nearby pickaxe operation attributed to this host.
void ObserveBreak(UEdGraph* Graph, UEdGraphPin* Exec, UK2Node_BreakStruct* Op)
{
    auto* Armed = When(Graph, Exec, Read(Graph, TEXT("ArmedForBreak")));
    auto* LocalPawn = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerPawn")));
    auto* IsMiner = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    Wire(Pin(Op, TEXT("Miner")), Pin(IsMiner, TEXT("A")));
    Wire(LocalPawn, Pin(IsMiner, TEXT("B")));
    auto* Owned = When(Graph, When(Graph, Armed, Valid(Graph, LocalPawn)), Out(IsMiner));
    auto* Seed = Read(Graph, TEXT("ScanSeed"));
    auto* Dist = Call(Graph, Math::StaticClass(), TEXT("Vector_DistanceSquared"));
    Wire(Pin(Op, TEXT("HitPos")), Pin(Dist, TEXT("V1")));
    Wire(Seed, Pin(Dist, TEXT("V2")));
    auto* Within = Call(Graph, Math::StaticClass(), TEXT("LessEqual_FloatFloat"));
    Wire(Out(Dist), Pin(Within, TEXT("A")));
    Pin(Within, TEXT("B"))->DefaultValue = BreakDistanceSquared;
    auto* Match = When(Graph, Owned, Out(Within));
    auto* Now = Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds")));
    auto* Deadline = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(Deadline, TEXT("A")));
    Pin(Deadline, TEXT("B"))->DefaultValue = RemovalConfirmationSeconds;
    auto* Wait = Store(Graph, Match, TEXT("RemovalDeadline"), Out(Deadline));
    StoreLiteral(Graph, Wait, TEXT("AwaitingRemoval"), TEXT("true"));
}

// Confirm actual removal before clearing or reusing the snapshot for a new target.
void ConfirmBreak(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UClass* SaveClass)
{
    auto* Pending = When(Graph, Exec, Read(Graph, TEXT("AwaitingRemoval")));
    auto* Seed = Read(Graph, TEXT("ScanSeed"));
    auto* Ore = Read(Graph, TEXT("ScanOre"));
    auto* Check = Node<UK2Node_IfThenElse>(Graph);
    Check->AllocateDefaultPins();
    Wire(Pending, Pin(Check, TEXT("execute")));
    Wire(SampleOre(Graph, Terrain, Seed, Ore), Pin(Check, TEXT("Condition")));
    auto* Now = Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds")));
    auto* Expired = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_FloatFloat"));
    Wire(Now, Pin(Expired, TEXT("A")));
    Wire(Read(Graph, TEXT("RemovalDeadline")), Pin(Expired, TEXT("B")));
    StoreLiteral(Graph, When(Graph, Then(Check), Out(Expired)), TEXT("AwaitingRemoval"), TEXT("false"));
    auto* Break = StoreLiteral(Graph, Pin(Check, TEXT("else")), TEXT("AwaitingRemoval"), TEXT("false"));
    auto* Start = StoreLiteral(Graph, Break, TEXT("ArmedForBreak"), TEXT("false"));
    Start = StoreLiteral(Graph, Start, TEXT("ChainCursor"), TEXT("0"));
    Start = StoreLiteral(Graph, Start, TEXT("NextCarveAt"), TEXT("0.0"));
    Start = StoreLiteral(Graph, Start, TEXT("ChainActive"), TEXT("true"));
    if (SaveClass) Record(Graph, Start, SaveClass, Append(Graph, nullptr, TEXT("VM_chain_started")));
}

// Apply only the mask for a supported stock material.
void ApplyMask(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Point,
    UEdGraphPin* OreName, const TArray<FVeinMask>& Masks)
{
    auto* Transform = Call(Graph, Math::StaticClass(), TEXT("MakeTransform"));
    Wire(Point, Pin(Transform, TEXT("Location")));
    Pin(Transform, TEXT("Scale"))->DefaultValue = ChainScale;
    for (const auto& Mask : Masks)
    {
        auto* IsMaterial = Call(Graph, Strings::StaticClass(), TEXT("EqualEqual_StrStr"));
        Wire(OreName, Pin(IsMaterial, TEXT("A")));
        Pin(IsMaterial, TEXT("B"))->DefaultValue = Mask.Material;
        auto* Match = Node<UK2Node_IfThenElse>(Graph);
        Match->AllocateDefaultPins();
        Wire(Exec, Pin(Match, TEXT("execute")));
        Wire(Out(IsMaterial), Pin(Match, TEXT("Condition")));
        auto* Carve = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("CarveWithCSGBuild"), Then(Match), Terrain);
        GetDefault<K2>()->TrySetDefaultObject(*Pin(Carve, TEXT("CSGModel")), Mask.Class);
        Wire(Out(Transform), Pin(Carve, TEXT("Transform")));
        Exec = Pin(Match, TEXT("else"));
    }
}

// Advance an authorized batch after checking that the target still contains the same ore.
void RunChain(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, const TArray<FVeinMask>& Masks, UClass* SaveClass)
{
    auto* Active = When(Graph, Exec, Read(Graph, TEXT("ChainActive")));
    auto* Now = Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds")));
    auto* Due = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_FloatFloat"));
    Wire(Now, Pin(Due, TEXT("A")));
    Wire(Read(Graph, TEXT("NextCarveAt")), Pin(Due, TEXT("B")));
    auto* Ready = When(Graph, Active, Out(Due));
    auto* Cursor = Read(Graph, TEXT("ChainCursor"));
    auto* QueueLength = Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("ScanMatches")));
    auto* Below = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(Cursor, Pin(Below, TEXT("A")));
    Wire(QueueLength, Pin(Below, TEXT("B")));
    auto* More = Node<UK2Node_IfThenElse>(Graph);
    More->AllocateDefaultPins();
    Wire(Ready, Pin(More, TEXT("execute")));
    Wire(Out(Below), Pin(More, TEXT("Condition")));
    auto* Stopped = StoreLiteral(Graph, Pin(More, TEXT("else")), TEXT("ChainActive"), TEXT("false"));
    if (SaveClass) Record(Graph, Stopped, SaveClass, Append(Graph, nullptr, TEXT("VM_chain_complete")));

    auto* Entry = VectorArray(Graph, TEXT("Array_Get"), TEXT("ScanMatches"));
    Wire(Cursor, Pin(Entry, TEXT("Index")));
    auto* Stored = Store(Graph, Then(More), TEXT("ScanCurrent"), Pin(Entry, TEXT("Item")));
    auto* Point = Read(Graph, TEXT("ScanCurrent"));
    auto* Next = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
    Wire(Cursor, Pin(Next, TEXT("A")));
    Pin(Next, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Advance = Store(Graph, Stored, TEXT("ChainCursor"), Out(Next));

    auto* Ore = Read(Graph, TEXT("ScanOre"));
    auto* OreName = TextValue(Graph, Ore, TEXT("GetObjectName"), TEXT("Object"), System::StaticClass());
    auto* CanDig = When(Graph, Advance, SampleOre(Graph, Terrain, Point, Ore));
    // Space adjacent terrain edits at the rate used by the complete diagnostic carve.
    auto* NextCarve = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(NextCarve, TEXT("A")));
    Pin(NextCarve, TEXT("B"))->DefaultValue = FString::SanitizeFloat(SampleInterval);
    auto* Reserved = Store(Graph, CanDig, TEXT("NextCarveAt"), Out(NextCarve));
    ApplyMask(Graph, Reserved, Terrain, Point, OreName, Masks);
}
