// Test the host's native break gate and advance a masked CSG work queue over successive ticks.

// Match a previously scanned surface without reacting to an unrelated nearby pickaxe swing.
constexpr TCHAR BreakDistanceSquared[] = TEXT("625.0");
// Terrain may commit after the native pickaxe operation first enters the array.
constexpr TCHAR RemovalConfirmationSeconds[] = TEXT("0.6");
// Skip consumed samples in bounded runs, submitting at most one merged cut per tick.
constexpr int32 StockScanBudget = 64;
// Leave room for rendering between terrain commits on the local miner.
constexpr TCHAR HostCutInterval[] = TEXT("0.05");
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
    // Use the native impact for overflow even after the player turns away.
    FEdGraphPinType Vector;
    Vector.PinCategory = K2::PC_Struct;
    Vector.PinSubCategoryObject = TBaseStructure<FVector>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ChainHitPos"), Vector));
}

// Keep the snapshot only for a nearby pickaxe operation by this miner.
void ObserveBreak(UEdGraph* Graph, UEdGraphPin* Exec, UK2Node_BreakStruct* Op, UEdGraphPin* Digger)
{
    auto* Armed = When(Graph, Exec, Read(Graph, TEXT("ArmedForBreak")));
    auto* LocalPawn = Digger ? Digger : Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerPawn")));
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
    Pin(Within, TEXT("B"))->DefaultValue = Digger ? GuestBreakDistanceSquared : BreakDistanceSquared;
    auto* Match = When(Graph, Owned, Out(Within));
    Match = Store(Graph, Match, TEXT("ChainHitPos"), Pin(Op, TEXT("HitPos")));
    auto* Now = Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds")));
    auto* Deadline = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(Deadline, TEXT("A")));
    Pin(Deadline, TEXT("B"))->DefaultValue = RemovalConfirmationSeconds;
    auto* Wait = Store(Graph, Match, TEXT("RemovalDeadline"), Out(Deadline));
    StoreLiteral(Graph, Wait, TEXT("AwaitingRemoval"), TEXT("true"));
}

// Confirm actual removal before clearing or reusing the snapshot for a new target.
void ConfirmBreak(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UClass* SaveClass,
    bool StockOnly = false, bool Guest = false)
{
    auto* Pending = When(Graph, Exec, Read(Graph, TEXT("AwaitingRemoval")));
    auto* Seed = Read(Graph, TEXT("ScanSeed"));
    auto* Ore = Read(Graph, TEXT("ScanOre"));
    auto* Check = Node<UK2Node_IfThenElse>(Graph);
    Check->AllocateDefaultPins();
    UEdGraphPin* StillThere = nullptr;
    if (Guest)
    {
        Pending = CheckGuestRemoval(Graph, Pending, Terrain, Ore);
        auto* NoRemoval = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
        Wire(Read(Graph, TEXT("GuestRemovalSeen")), Pin(NoRemoval, TEXT("A")));
        StillThere = Out(NoRemoval);
    }
    else StillThere = SampleOre(Graph, Terrain, Seed, Ore);
    Wire(Pending, Pin(Check, TEXT("execute")));
    Wire(StillThere, Pin(Check, TEXT("Condition")));
    auto* Now = Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds")));
    auto* Expired = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_FloatFloat"));
    Wire(Now, Pin(Expired, TEXT("A")));
    Wire(Read(Graph, TEXT("RemovalDeadline")), Pin(Expired, TEXT("B")));
    StoreLiteral(Graph, When(Graph, Then(Check), Out(Expired)), TEXT("AwaitingRemoval"), TEXT("false"));
    auto* Break = StoreLiteral(Graph, Pin(Check, TEXT("else")), TEXT("AwaitingRemoval"), TEXT("false"));
    auto* Start = StoreLiteral(Graph, Break, TEXT("ArmedForBreak"), TEXT("false"));
    Start = StoreLiteral(Graph, Start, TEXT("ChainCursor"), TEXT("0"));
    Start = StoreLiteral(Graph, Start, TEXT("NextCarveAt"), TEXT("0.0"));
    if (StockOnly) Start = PlanStockCuts(Graph, StoreLiteral(Graph, Start, TEXT("StockCutRound"), TEXT("0")));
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
void RunChain(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, const TArray<FVeinMask>& Masks,
    UClass* SaveClass, UEdGraphPin* MinerState = nullptr, bool Guest = false)
{
    // Only stock cuts suppress loose drops. Legacy CSG masks keep their native payout.
    const bool StockOnly = MinerState != nullptr;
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
    if (StockOnly) FlushStockDrops(Graph, AdvanceStockRound(Graph, Pin(More, TEXT("else"))));
    else
    {
        auto* Stopped = StoreLiteral(Graph, Pin(More, TEXT("else")), TEXT("ChainActive"), TEXT("false"));
        if (SaveClass) Record(Graph, Stopped, SaveClass, Append(Graph, nullptr, TEXT("VM_chain_complete")));
    }

    auto* Submit = Then(More);
    UK2Node_MacroInstance* Batch = nullptr;
    UEdGraphPin* Bag = nullptr;
    if (StockOnly)
    {
        Bag = Out(Call(Graph, AFSDPlayerState::StaticClass(), TEXT("GetPlayerResourceComponent"), nullptr, MinerState));
        Submit = When(Graph, When(Graph, Submit, Valid(Graph, MinerState)), Valid(Graph, Bag));
        Batch = ScanLoop(Graph, Submit);
        Pin(Batch, TEXT("LastIndex"))->DefaultValue = FString::FromInt(StockScanBudget - 1);
        // Never start the retry pass inside a first-pass batch.
        Submit = When(Graph, Pin(Batch, TEXT("LoopBody")), Out(Below));
    }
    auto* Entry = VectorArray(Graph, TEXT("Array_Get"), TEXT("ScanMatches"));
    auto* CutIndex = Cursor;
    if (StockOnly)
    {
        // Keep the ore attached near the original hit while clearing the far end.
        auto* Last = Out(VectorArray(Graph, TEXT("Array_LastIndex"), TEXT("ScanMatches")));
        auto* Reverse = Call(Graph, Math::StaticClass(), TEXT("Subtract_IntInt"));
        Wire(Last, Pin(Reverse, TEXT("A")));
        Wire(Cursor, Pin(Reverse, TEXT("B")));
        // Freeze the index before advancing the cursor, including in pure Blueprint expressions.
        Submit = Store(Graph, Submit, TEXT("StockNeighbor"), Out(Reverse));
        CutIndex = Read(Graph, TEXT("StockNeighbor"));
    }
    Wire(CutIndex, Pin(Entry, TEXT("Index")));
    auto* Stored = Store(Graph, Submit, TEXT("ScanCurrent"), Pin(Entry, TEXT("Item")));
    auto* Point = Read(Graph, TEXT("ScanCurrent"));
    auto* Next = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
    Wire(Cursor, Pin(Next, TEXT("A")));
    Pin(Next, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Advance = Store(Graph, Stored, TEXT("ChainCursor"), Out(Next));

    auto* Ore = Read(Graph, TEXT("ScanOre"));
    auto* OreName = TextValue(Graph, Ore, TEXT("GetObjectName"), TEXT("Object"), System::StaticClass());
    auto* NeedsCut = SampleOre(Graph, Terrain, Point, Ore);
    UEdGraphPin* Span = nullptr;
    if (StockOnly)
    {
        // Replay the exact merged footprint first, then retry only surviving ore at individual points.
        auto* First = FirstStockRound(Graph);
        auto* Size = Call(Graph, Math::StaticClass(), TEXT("SelectVector"));
        Wire(StockSpan(Graph, CutIndex), Pin(Size, TEXT("A")));
        Wire(First, Pin(Size, TEXT("bPickA")));
        Span = Out(Size);
        auto* Min = Call(Graph, Math::StaticClass(), TEXT("GetMinElement"));
        Wire(Span, Pin(Min, TEXT("A")));
        auto* Unmerged = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_FloatFloat"));
        Wire(Out(Min), Pin(Unmerged, TEXT("A")));
        Advance = When(Graph, Advance, Out(Unmerged));
        auto* CoverFootprint = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
        Wire(First, Pin(CoverFootprint, TEXT("A")));
        Wire(NeedsCut, Pin(CoverFootprint, TEXT("B")));
        NeedsCut = Out(CoverFootprint);
    }
    auto* CanDig = When(Graph, Advance, NeedsCut);
    auto* NextCarve = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(NextCarve, TEXT("A")));
    Pin(NextCarve, TEXT("B"))->DefaultValue = StockOnly ? FString(Guest ? GuestCutInterval : HostCutInterval)
                                                        : FString::SanitizeFloat(SampleInterval);
    auto* Reserved = Store(Graph, CanDig, TEXT("NextCarveAt"), Out(NextCarve));
    if (StockOnly)
    {
        auto* Start = BeginStockBatch(Graph, Reserved, Terrain, Masks);
        auto* Cut = ApplyStockCut(Graph, Start, Terrain, Point, Span, Guest);
        Wire(FinishStockBatch(Graph, Cut, Terrain, Bag), Pin(Batch, TEXT("Break")));
    }
    else ApplyMask(Graph, Reserved, Terrain, Point, OreName, Masks);
}
