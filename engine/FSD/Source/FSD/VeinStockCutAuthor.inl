// Author native follow-up strikes for the host and its per-player guest workers.
// The first confirmed swing supplies the owner and direction. Never synthesize player input.
constexpr TCHAR RetryDelay[] = TEXT("0.065");
constexpr TCHAR StrikeReachSquared[] = TEXT("38025.0"); // 195 cm
constexpr TCHAR StrikeStep[] = TEXT("96.0");
constexpr TCHAR DensityGrid[] = TEXT("72.0"); // three sample spacings
constexpr TCHAR StrikeLimit[] = TEXT("36");
constexpr TCHAR LargeStrikeLimit[] = TEXT("900");
constexpr TCHAR LargeChainLifetime[] = TEXT("150.0");
constexpr TCHAR CleanupLimit[] = TEXT("2"); // Includes retries and counts against StrikeLimit.
constexpr TCHAR ChainLifetime[] = TEXT("4.5");

void StockCutMembers(UBlueprint* BP)
{
    FEdGraphPinType Vector;
    Vector.PinCategory = K2::PC_Struct;
    Vector.PinSubCategoryObject = TBaseStructure<FVector>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StrikeTarget"), Vector));
    Vector.ContainerType = EPinContainerType::Array;
    for (auto* Name : {TEXT("StrikePath"), TEXT("StrikePending"), TEXT("StrikeKept"), TEXT("DensityCells"), TEXT("StrikeRemnants")})
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Name, Vector));

    FEdGraphPinType Count;
    Count.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DensityIndex"), Count));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CleanupStrikes"), Count));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("RampCount"), Count));
    Count.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DensityCounts"), Count));
    FEdGraphPinType Number;
    Number.PinCategory = K2::PC_Float;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StrikeScore"), Number));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StrikeDeadline"), Number));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ConfirmAt"), Number));
    FEdGraphPinType Flag;
    Flag.PinCategory = K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CheckStrike"), Flag));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("HasDistantOre"), Flag));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CleanupActive"), Flag));
}

// A failed guard stops this worker. No unclaimed balance is kept between strikes.
UEdGraphPin* RequireStrike(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Condition)
{
    auto* Pass = When(Graph, Exec, Condition);
    StoreLiteral(Graph, Pin(Pass->GetOwningNode(), TEXT("else")), TEXT("ChainActive"), TEXT("false"));
    return Pass;
}

UEdGraphPin* StartStrikes(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* End = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds"))), Pin(End, TEXT("A")));
    auto* Duration = Call(Graph, Math::StaticClass(), TEXT("SelectFloat"));
    Pin(Duration, TEXT("A"))->DefaultValue = LargeChainLifetime;
    Pin(Duration, TEXT("B"))->DefaultValue = ChainLifetime;
    Wire(Read(Graph, TEXT("LargeScan")), Pin(Duration, TEXT("bPickA")));
    Wire(Out(Duration), Pin(End, TEXT("B")));
    auto* Start = Store(Graph, Exec, TEXT("StrikeDeadline"), Out(End));
    Start = StoreLiteral(Graph, Start, TEXT("RampCount"), TEXT("0"));
    Start = StoreLiteral(Graph, Start, TEXT("CheckStrike"), TEXT("false"));
    Start = StoreLiteral(Graph, Start, TEXT("CleanupActive"), TEXT("false"));
    Start = StoreLiteral(Graph, Start, TEXT("CleanupStrikes"), TEXT("0"));
    Start = Then(VectorArray(Graph, TEXT("Array_Clear"), TEXT("StrikeRemnants"), Start));
    auto* Reset = VectorArray(Graph, TEXT("Array_Clear"), TEXT("StrikePath"), Start);
    auto* Seed = AddSample(Graph, Then(Reset), TEXT("StrikePath"), Read(Graph, TEXT("ScanSeed")));
    return Store(Graph, Seed, TEXT("StrikePending"), Read(Graph, TEXT("ScanMatches")));
}

// Count nearby live samples in a single pass. Bins are only a ranking aid.
// Always target an actual point on the original vein, never the grid center.
void RankStrike(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Point, UEdGraphPin* Origin)
{
    auto* Grid = Call(Graph, Math::StaticClass(), TEXT("Vector_SnappedToGrid"));
    Wire(Point, Pin(Grid, TEXT("InVect")));
    Pin(Grid, TEXT("InGridSize"))->DefaultValue = DensityGrid;
    auto* Find = VectorArray(Graph, TEXT("Array_Find"), TEXT("DensityCells"));
    Wire(Out(Grid), Pin(Find, TEXT("ItemToFind")));
    auto* Save = Store(Graph, Exec, TEXT("DensityIndex"), Out(Find));
    auto* Index = Read(Graph, TEXT("DensityIndex"));
    auto* Missing = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(Index, Pin(Missing, TEXT("A")));
    auto* First = When(Graph, Save, Out(Missing));
    auto* Insert = VectorArray(Graph, TEXT("Array_Add"), TEXT("DensityCells"), First);
    Wire(Out(Grid), Pin(Insert, TEXT("NewItem")));
    auto* Init = VectorArray(Graph, TEXT("Array_Add"), TEXT("DensityCounts"), Then(Insert));
    Pin(Init, TEXT("NewItem"))->DefaultValue = TEXT("1");

    auto* Count = VectorArray(Graph, TEXT("Array_Get"), TEXT("DensityCounts"));
    Wire(Index, Pin(Count, TEXT("Index")));
    auto* Add = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
    Wire(Pin(Count, TEXT("Item")), Pin(Add, TEXT("A")));
    Pin(Add, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Increment = VectorArray(Graph, TEXT("Array_Set"), TEXT("DensityCounts"), Pin(First->GetOwningNode(), TEXT("else")));
    Wire(Index, Pin(Increment, TEXT("Index")));
    Wire(Out(Add), Pin(Increment, TEXT("Item")));

    // Prefer thick ore. Break ties in favor of a step near one pickaxe diameter.
    auto* Weight = Call(Graph, Math::StaticClass(), TEXT("Multiply_IntFloat"));
    Wire(Pin(Count, TEXT("Item")), Pin(Weight, TEXT("A")));
    Pin(Weight, TEXT("B"))->DefaultValue = TEXT("100.0");
    auto* Distance = Call(Graph, Math::StaticClass(), TEXT("Vector_Distance"));
    Wire(Point, Pin(Distance, TEXT("V1")));
    Wire(Origin, Pin(Distance, TEXT("V2")));
    auto* Offset = Call(Graph, Math::StaticClass(), TEXT("Subtract_FloatFloat"));
    Wire(Out(Distance), Pin(Offset, TEXT("A")));
    Pin(Offset, TEXT("B"))->DefaultValue = StrikeStep;
    auto* Error = Call(Graph, Math::StaticClass(), TEXT("Abs"));
    Wire(Out(Offset), Pin(Error, TEXT("A")));
    auto* Score = Call(Graph, Math::StaticClass(), TEXT("Subtract_FloatFloat"));
    Wire(Out(Weight), Pin(Score, TEXT("A")));
    Wire(Out(Error), Pin(Score, TEXT("B")));
    auto* Better = Call(Graph, Math::StaticClass(), TEXT("Greater_FloatFloat"));
    Wire(Out(Score), Pin(Better, TEXT("A")));
    Wire(Read(Graph, TEXT("StrikeScore")), Pin(Better, TEXT("B")));
    auto* Winner = Store(Graph, When(Graph, Then(Increment), Out(Better)), TEXT("StrikeScore"), Out(Score));
    Store(Graph, Winner, TEXT("StrikeTarget"), Point);
}

// A pass without a density winner has at most one live sample per local cell.
// Save those samples across backtracking, leaving unexplored distant points alone.
UEdGraphPin* RememberSingletons(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Origin)
{
    auto* Loop = ForEachMapping(Graph, Exec, Read(Graph, TEXT("StrikePending")));
    auto* Point = Pin(Loop, TEXT("Array Element"));
    auto* Distance = Call(Graph, Math::StaticClass(), TEXT("Vector_DistanceSquared"));
    Wire(Point, Pin(Distance, TEXT("V1")));
    Wire(Origin, Pin(Distance, TEXT("V2")));
    auto* Local = Call(Graph, Math::StaticClass(), TEXT("LessEqual_FloatFloat"));
    Wire(Out(Distance), Pin(Local, TEXT("A")));
    Pin(Local, TEXT("B"))->DefaultValue = StrikeReachSquared;
    AddSample(Graph, When(Graph, Pin(Loop, TEXT("LoopBody")), Out(Local)), TEXT("StrikeRemnants"), Point);
    return Pin(Loop, TEXT("Completed"));
}

// Keep distant branches for later and discard missing ore permanently. Once the current
// branch runs out, pop one position per tick instead of rescanning every branch at once.
UEdGraphPin* SelectStrike(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain)
{
    auto* Reset = StoreLiteral(Graph, Exec, TEXT("StrikeScore"), TEXT("0.0"));
    Reset = StoreLiteral(Graph, Reset, TEXT("HasDistantOre"), TEXT("false"));
    for (auto* Name : {TEXT("DensityCells"), TEXT("DensityCounts"), TEXT("StrikeKept")})
        Reset = Then(VectorArray(Graph, TEXT("Array_Clear"), Name, Reset));
    auto* Last = Out(VectorArray(Graph, TEXT("Array_LastIndex"), TEXT("StrikePath")));
    auto* Top = VectorArray(Graph, TEXT("Array_Get"), TEXT("StrikePath"));
    Wire(Last, Pin(Top, TEXT("Index")));
    auto* Origin = Read(Graph, TEXT("ScanCurrent"));
    auto* Center = Store(Graph, Reset, TEXT("ScanCurrent"), Pin(Top, TEXT("Item")));
    auto* Loop = ForEachMapping(Graph, Center, Read(Graph, TEXT("StrikePending")));
    auto* Point = Pin(Loop, TEXT("Array Element"));
    auto* Dist = Call(Graph, Math::StaticClass(), TEXT("Vector_DistanceSquared"));
    Wire(Point, Pin(Dist, TEXT("V1")));
    Wire(Origin, Pin(Dist, TEXT("V2")));
    auto* Outside = Call(Graph, Math::StaticClass(), TEXT("Greater_FloatFloat"));
    Wire(Out(Dist), Pin(Outside, TEXT("A")));
    Pin(Outside, TEXT("B"))->DefaultValue = TEXT("2916.0"); // 54 cm core, excluded from dense ranking
    auto* Fresh = When(Graph, Pin(Loop, TEXT("LoopBody")), Out(Outside));
    // A native carve can leave a thin lip inside the core. Never queue the strike
    // center itself: it already had its ordinary retry.
    auto* OffCenter = Call(Graph, Math::StaticClass(), TEXT("Greater_FloatFloat"));
    Wire(Out(Dist), Pin(OffCenter, TEXT("A")));
    auto* Rim = When(Graph, Pin(Fresh->GetOwningNode(), TEXT("else")), Out(OffCenter));
    auto* Remains = When(Graph, Rim, SampleOre(Graph, Terrain, Point, Read(Graph, TEXT("ScanOre"))));
    AddSample(Graph, Remains, TEXT("StrikeRemnants"), Point);
    auto* Near = Call(Graph, Math::StaticClass(), TEXT("LessEqual_FloatFloat"));
    Wire(Out(Dist), Pin(Near, TEXT("A")));
    Pin(Near, TEXT("B"))->DefaultValue = StrikeReachSquared;
    auto* Local = When(Graph, Fresh, Out(Near));
    auto* Live = When(Graph, Local, SampleOre(Graph, Terrain, Point, Read(Graph, TEXT("ScanOre"))));
    auto* Retain = VectorArray(Graph, TEXT("Array_Add"), TEXT("StrikeKept"), Live);
    Wire(Point, Pin(Retain, TEXT("NewItem")));
    RankStrike(Graph, Then(Retain), Point, Origin);
    auto* Later = VectorArray(Graph, TEXT("Array_Add"), TEXT("StrikeKept"), Pin(Local->GetOwningNode(), TEXT("else")));
    Wire(Point, Pin(Later, TEXT("NewItem")));
    StoreLiteral(Graph, Then(Later), TEXT("HasDistantOre"), TEXT("true"));
    auto* Kept = Store(Graph, Pin(Loop, TEXT("Completed")), TEXT("StrikePending"), Read(Graph, TEXT("StrikeKept")));
    auto* Found = Call(Graph, Math::StaticClass(), TEXT("Greater_FloatFloat"));
    Wire(Read(Graph, TEXT("StrikeScore")), Pin(Found, TEXT("A")));
    auto* Chosen = When(Graph, Kept, Out(Found));
    auto* Back = Call(Graph, Math::StaticClass(), TEXT("Greater_IntInt"));
    Wire(Last, Pin(Back, TEXT("A")));
    auto* Saved = RememberSingletons(Graph, Pin(Chosen->GetOwningNode(), TEXT("else")), Origin);
    auto* CanBacktrack = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Read(Graph, TEXT("HasDistantOre")), Pin(CanBacktrack, TEXT("A")));
    Wire(Out(Back), Pin(CanBacktrack, TEXT("B")));
    auto* Branch = When(Graph, Saved, Out(CanBacktrack));
    auto* Pop = VectorArray(Graph, TEXT("Array_Remove"), TEXT("StrikePath"), Branch);
    Wire(Last, Pin(Pop, TEXT("IndexToRemove")));
    auto* Any = Call(Graph, Math::StaticClass(), TEXT("Greater_IntInt"));
    Wire(Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("StrikeRemnants"))), Pin(Any, TEXT("A")));
    auto* Finish = RequireStrike(Graph, Pin(Branch->GetOwningNode(), TEXT("else")), Out(Any));
    StoreLiteral(Graph, Finish, TEXT("CleanupActive"), TEXT("true"));

    // A point that was isolated at the edge of one search can win on another branch.
    auto* Remove = VectorArray(Graph, TEXT("Array_RemoveItem"), TEXT("StrikeRemnants"), Chosen);
    Wire(Read(Graph, TEXT("StrikeTarget")), Pin(Remove, TEXT("Item")));
    auto* Push = AddSample(Graph, Then(Remove), TEXT("StrikePath"), Read(Graph, TEXT("StrikeTarget")));
    return StoreLiteral(Graph, Push, TEXT("CheckStrike"), TEXT("true"));
}

// Check at most 32 saved points per update. A later strike or another player may
// already have cleared them. Consume each point once, with the usual single retry.
UEdGraphPin* SelectRemnant(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain)
{
    auto* Loop = ScanLoop(Graph, Exec);
    Pin(Loop, TEXT("LastIndex"))->DefaultValue = TEXT("31");
    auto* Last = Out(VectorArray(Graph, TEXT("Array_LastIndex"), TEXT("StrikeRemnants")));
    auto* Empty = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(Last, Pin(Empty, TEXT("A")));
    auto* Done = When(Graph, Pin(Loop, TEXT("LoopBody")), Out(Empty));
    auto* Stop = StoreLiteral(Graph, Done, TEXT("ChainActive"), TEXT("false"));
    Wire(Stop, Pin(Loop, TEXT("Break")));
    auto* Item = VectorArray(Graph, TEXT("Array_Get"), TEXT("StrikeRemnants"));
    Wire(Last, Pin(Item, TEXT("Index")));
    auto* Save = Store(Graph, Pin(Done->GetOwningNode(), TEXT("else")), TEXT("StrikeTarget"), Pin(Item, TEXT("Item")));
    auto* Pop = VectorArray(Graph, TEXT("Array_Remove"), TEXT("StrikeRemnants"), Save);
    Wire(Last, Pin(Pop, TEXT("IndexToRemove")));
    auto* Live = When(Graph, Then(Pop), SampleOre(Graph, Terrain, Read(Graph, TEXT("StrikeTarget")), Read(Graph, TEXT("ScanOre"))));
    Wire(StoreLiteral(Graph, Live, TEXT("CheckStrike"), TEXT("true")), Pin(Loop, TEXT("Break")));
    return When(Graph, Pin(Loop, TEXT("Completed")), Read(Graph, TEXT("CheckStrike")));
}

// Only dense, uninterrupted work ramps up. Restarts and cleanup use the slow gap.
UEdGraphPin* ScheduleStrike(UEdGraph* Graph, UEdGraphPin* Choose, UEdGraphPin* Once,
    UEdGraphPin* Edge, UEdGraphPin* Now)
{
    auto* Enough = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_IntInt"));
    Wire(Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("StrikePending"))), Pin(Enough, TEXT("A")));
    Pin(Enough, TEXT("B"))->DefaultValue = TEXT("24");
    auto* Dense = When(Graph, Choose, Out(Enough));
    auto* Reset = StoreLiteral(Graph, Pin(Dense->GetOwningNode(), TEXT("else")), TEXT("RampCount"), TEXT("0"));
    Wire(Once, Pin(Reset->GetOwningNode(), TEXT("execute")));
    Wire(Edge, Pin(Reset->GetOwningNode(), TEXT("execute")));
    auto* Count = Read(Graph, TEXT("RampCount"));
    auto* Inc = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
    Wire(Count, Pin(Inc, TEXT("A")));
    Pin(Inc, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Advance = Store(Graph, Dense, TEXT("RampCount"), Out(Inc));

    auto GapAfter = [Graph, Count](const TCHAR* Threshold, const TCHAR* Seconds, UEdGraphPin* Previous) {
        auto* Past = Call(Graph, Math::StaticClass(), TEXT("Greater_IntInt"));
        Wire(Count, Pin(Past, TEXT("A")));
        Pin(Past, TEXT("B"))->DefaultValue = Threshold;
        auto* Gap = Call(Graph, Math::StaticClass(), TEXT("SelectFloat"));
        Wire(Out(Past), Pin(Gap, TEXT("bPickA")));
        Pin(Gap, TEXT("A"))->DefaultValue = Seconds;
        if (Previous) Wire(Previous, Pin(Gap, TEXT("B")));
        else Pin(Gap, TEXT("B"))->DefaultValue = TEXT("0.049");
        return Out(Gap);
    };
    auto* Normal = GapAfter(TEXT("5"), TEXT("0.033"), nullptr);
    auto* Delay = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(Delay, TEXT("A")));
    Wire(GapAfter(TEXT("17"), TEXT("0.016"), Normal), Pin(Delay, TEXT("B")));
    auto* Schedule = Store(Graph, Advance, TEXT("NextCarveAt"), Out(Delay));
    Wire(Reset, Pin(Schedule->GetOwningNode(), TEXT("execute")));
    return Schedule;
}

// The native dig owns both the replicated terrain operation and the miner's payout.
void RunStrikes(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Digger)
{
    auto* Now = Out(Call(Graph, Game::StaticClass(), TEXT("GetTimeSeconds")));
    auto* TimeLeft = Call(Graph, Math::StaticClass(), TEXT("Less_FloatFloat"));
    Wire(Now, Pin(TimeLeft, TEXT("A")));
    Wire(Read(Graph, TEXT("StrikeDeadline")), Pin(TimeLeft, TEXT("B")));
    auto* Below = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(Read(Graph, TEXT("ChainCursor")), Pin(Below, TEXT("A")));
    auto* BudgetLimit = Call(Graph, Math::StaticClass(), TEXT("SelectInt"));
    Pin(BudgetLimit, TEXT("A"))->DefaultValue = LargeStrikeLimit;
    Pin(BudgetLimit, TEXT("B"))->DefaultValue = StrikeLimit;
    Wire(Read(Graph, TEXT("LargeScan")), Pin(BudgetLimit, TEXT("bPickA")));
    Wire(Out(BudgetLimit), Pin(Below, TEXT("B")));
    // Hosts can stop an extended chain by switching the option off.
    auto* Normal = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Read(Graph, TEXT("LargeScan")), Pin(Normal, TEXT("A")));
    auto* Enabled = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(Normal), Pin(Enabled, TEXT("A")));
    Wire(Read(Graph, TEXT("LargeVeins")), Pin(Enabled, TEXT("B")));
    Exec = RequireStrike(Graph, Exec, Out(Enabled));
    auto* Allowed = RequireStrike(Graph, RequireStrike(Graph, Exec, Out(TimeLeft)), Out(Below));
    auto* Same = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    Wire(Digger, Pin(Same, TEXT("A")));
    Wire(Read(Graph, TEXT("ChainMiner")), Pin(Same, TEXT("B")));
    auto* Owner = RequireStrike(Graph, RequireStrike(Graph, Allowed, Valid(Graph, Digger)), Out(Same));
    auto* Component = Call(Graph, AActor::StaticClass(), TEXT("GetComponentByClass"), nullptr, Digger);
    GetDefault<K2>()->TrySetDefaultObject(*Pin(Component, TEXT("ComponentClass")), UInventoryComponent::StaticClass());
    auto* Inventory = CoopCast(Graph, Out(Component), UInventoryComponent::StaticClass());
    auto* Pick = Read(Graph, TEXT("MiningItem"), UInventoryComponent::StaticClass(), Inventory);
    auto* Ready = RequireStrike(Graph, RequireStrike(Graph, Owner, Valid(Graph, Inventory)), Valid(Graph, Pick));

    auto* Point = Read(Graph, TEXT("StrikeTarget"));
    auto* Check = When(Graph, Ready, Read(Graph, TEXT("CheckStrike")));
    auto* Retry = When(Graph, Check, SampleOre(Graph, Terrain, Point, Read(Graph, TEXT("ScanOre"))));
    // A native carve can take several frames. Wait without spending a strike.
    auto* Early = Call(Graph, Math::StaticClass(), TEXT("Less_FloatFloat"));
    Wire(Now, Pin(Early, TEXT("A")));
    Wire(Read(Graph, TEXT("ConfirmAt")), Pin(Early, TEXT("B")));
    auto* Wait = When(Graph, Retry, Out(Early));
    auto* Pause = Store(Graph, Wait, TEXT("NextCarveAt"), Read(Graph, TEXT("ConfirmAt")));
    auto* Ramped = Call(Graph, Math::StaticClass(), TEXT("Greater_IntInt"));
    Wire(Read(Graph, TEXT("RampCount")), Pin(Ramped, TEXT("A")));
    Pin(Ramped, TEXT("B"))->DefaultValue = TEXT("5");
    StoreLiteral(Graph, When(Graph, Pause, Out(Ramped)), TEXT("RampCount"), TEXT("5"));
    auto* Once = StoreLiteral(Graph, Pin(Wait->GetOwningNode(), TEXT("else")), TEXT("CheckStrike"), TEXT("false"));
    auto* Cleared = StoreLiteral(Graph, Pin(Retry->GetOwningNode(), TEXT("else")), TEXT("CheckStrike"), TEXT("false"));
    auto* Cleanup = When(Graph, Pin(Check->GetOwningNode(), TEXT("else")), Read(Graph, TEXT("CleanupActive")));
    Wire(Cleared, Pin(Cleanup->GetOwningNode(), TEXT("execute")));
    auto* Choose = SelectStrike(Graph, Pin(Cleanup->GetOwningNode(), TEXT("else")), Terrain);
    auto* Edge = SelectRemnant(Graph, Cleanup, Terrain);

    auto* Schedule = ScheduleStrike(Graph, Choose, Once, Edge, Now);
    auto* Finishing = When(Graph, Schedule, Read(Graph, TEXT("CleanupActive")));
    auto* Remaining = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(Read(Graph, TEXT("CleanupStrikes")), Pin(Remaining, TEXT("A")));
    Pin(Remaining, TEXT("B"))->DefaultValue = CleanupLimit;
    auto* Budget = RequireStrike(Graph, Finishing, Out(Remaining));
    auto* Next = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
    Wire(Read(Graph, TEXT("CleanupStrikes")), Pin(Next, TEXT("A")));
    Pin(Next, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Spent = Store(Graph, Budget, TEXT("CleanupStrikes"), Out(Next));
    auto* Increment = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
    Wire(Read(Graph, TEXT("ChainCursor")), Pin(Increment, TEXT("A")));
    Pin(Increment, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Count = Store(Graph, Spent, TEXT("ChainCursor"), Out(Increment));
    Wire(Pin(Finishing->GetOwningNode(), TEXT("else")), Pin(Count->GetOwningNode(), TEXT("execute")));
    auto* Axis = Call(Graph, Math::StaticClass(), TEXT("MakeVector"));
    Pin(Axis, TEXT("X"))->DefaultValue = TEXT("1.0");
    auto* Probe = Ray(Graph, Terrain, Point, Out(Axis), PointRayLength, ELandscapeCellFilter::Any);
    auto* Hit = Break(Graph, FCSGRaycastHitInfo::StaticStruct(), Pin(Probe, TEXT("HitInfo")));
    auto* Ore = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    Wire(Material(Graph, Terrain, Pin(Hit, TEXT("Material"))), Pin(Ore, TEXT("A")));
    Wire(Read(Graph, TEXT("ScanOre")), Pin(Ore, TEXT("B")));
    auto* Confirmed = RequireStrike(Graph, RequireStrike(Graph, Count, Out(Probe)), Out(Ore));
    auto* At = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(At, TEXT("A")));
    Pin(At, TEXT("B"))->DefaultValue = RetryDelay;
    auto* Stamp = Store(Graph, Confirmed, TEXT("ConfirmAt"), Out(At));
    auto* Dig = Call(Graph, APickaxeItem::StaticClass(), TEXT("Server_DigBlock"), Stamp, Pick);
    Wire(Point, Pin(Dig, TEXT("carvePos")));
    Wire(Read(Graph, TEXT("ChainDirection")), Pin(Dig, TEXT("carveDirection")));
    Wire(Pin(Hit, TEXT("Material")), Pin(Dig, TEXT("TerrainMaterial")));
    Pin(Dig, TEXT("isSpecial"))->DefaultValue = TEXT("false");
}
