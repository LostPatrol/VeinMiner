// Author native follow-up strikes for the host and its per-player guest workers.
// The first confirmed swing supplies the owner and direction. Never synthesize player input.
constexpr TCHAR StrikeInterval[] = TEXT("0.065");
constexpr TCHAR StrikeReachSquared[] = TEXT("38025.0"); // 195 cm
constexpr TCHAR StrikeStep[] = TEXT("96.0");
constexpr TCHAR DensityGrid[] = TEXT("72.0"); // three sample spacings
constexpr TCHAR StrikeLimit[] = TEXT("36");
constexpr TCHAR ChainLifetime[] = TEXT("4.5");

void StockCutMembers(UBlueprint* BP)
{
    FEdGraphPinType Vector;
    Vector.PinCategory = K2::PC_Struct;
    Vector.PinSubCategoryObject = TBaseStructure<FVector>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StrikeTarget"), Vector));
    Vector.ContainerType = EPinContainerType::Array;
    for (auto* Name : {TEXT("StrikePath"), TEXT("StrikePending"), TEXT("StrikeKept"), TEXT("DensityCells")})
        check(FBlueprintEditorUtils::AddMemberVariable(BP, Name, Vector));

    FEdGraphPinType Count;
    Count.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DensityIndex"), Count));
    Count.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("DensityCounts"), Count));
    FEdGraphPinType Number;
    Number.PinCategory = K2::PC_Float;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StrikeScore"), Number));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StrikeDeadline"), Number));
    FEdGraphPinType Flag;
    Flag.PinCategory = K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("CheckStrike"), Flag));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("HasDistantOre"), Flag));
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
    Pin(End, TEXT("B"))->DefaultValue = ChainLifetime;
    auto* Start = Store(Graph, Exec, TEXT("StrikeDeadline"), Out(End));
    Start = StoreLiteral(Graph, Start, TEXT("CheckStrike"), TEXT("false"));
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

// Keep distant branches for later and discard missing ore permanently. Once the current
// branch runs out, pop one position per tick instead of rescanning every branch at once.
UEdGraphPin* SelectStrike(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* AfterSuccess)
{
    auto* Reset = StoreLiteral(Graph, Exec, TEXT("StrikeScore"), TEXT("0.0"));
    Wire(AfterSuccess, Pin(Reset->GetOwningNode(), TEXT("execute")));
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
    Pin(Outside, TEXT("B"))->DefaultValue = TEXT("2916.0"); // 54 cm cleared core
    auto* Fresh = When(Graph, Pin(Loop, TEXT("LoopBody")), Out(Outside));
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
    // Do not wait one guest tick per previous strike once all remaining ore is local.
    auto* Distant = RequireStrike(Graph, Pin(Chosen->GetOwningNode(), TEXT("else")), Read(Graph, TEXT("HasDistantOre")));
    auto* Branch = RequireStrike(Graph, Distant, Out(Back));
    auto* Pop = VectorArray(Graph, TEXT("Array_Remove"), TEXT("StrikePath"), Branch);
    Wire(Last, Pin(Pop, TEXT("IndexToRemove")));
    auto* Push = AddSample(Graph, Chosen, TEXT("StrikePath"), Read(Graph, TEXT("StrikeTarget")));
    return StoreLiteral(Graph, Push, TEXT("CheckStrike"), TEXT("true"));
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
    Pin(Below, TEXT("B"))->DefaultValue = StrikeLimit;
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
    auto* Once = StoreLiteral(Graph, Retry, TEXT("CheckStrike"), TEXT("false"));
    auto* Cleared = StoreLiteral(Graph, Pin(Retry->GetOwningNode(), TEXT("else")), TEXT("CheckStrike"), TEXT("false"));
    auto* Choose = SelectStrike(Graph, Pin(Check->GetOwningNode(), TEXT("else")), Terrain, Cleared);

    auto* Delay = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Now, Pin(Delay, TEXT("A")));
    Pin(Delay, TEXT("B"))->DefaultValue = StrikeInterval;
    auto* Schedule = Store(Graph, Choose, TEXT("NextCarveAt"), Out(Delay));
    Wire(Once, Pin(Schedule->GetOwningNode(), TEXT("execute")));
    auto* Increment = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
    Wire(Read(Graph, TEXT("ChainCursor")), Pin(Increment, TEXT("A")));
    Pin(Increment, TEXT("B"))->DefaultValue = TEXT("1");
    auto* Count = Store(Graph, Schedule, TEXT("ChainCursor"), Out(Increment));
    auto* Axis = Call(Graph, Math::StaticClass(), TEXT("MakeVector"));
    Pin(Axis, TEXT("X"))->DefaultValue = TEXT("1.0");
    auto* Probe = Ray(Graph, Terrain, Point, Out(Axis), PointRayLength, ELandscapeCellFilter::Any);
    auto* Hit = Break(Graph, FCSGRaycastHitInfo::StaticStruct(), Pin(Probe, TEXT("HitInfo")));
    auto* Ore = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    Wire(Material(Graph, Terrain, Pin(Hit, TEXT("Material"))), Pin(Ore, TEXT("A")));
    Wire(Read(Graph, TEXT("ScanOre")), Pin(Ore, TEXT("B")));
    auto* Confirmed = RequireStrike(Graph, RequireStrike(Graph, Count, Out(Probe)), Out(Ore));
    auto* Dig = Call(Graph, APickaxeItem::StaticClass(), TEXT("Server_DigBlock"), Confirmed, Pick);
    Wire(Point, Pin(Dig, TEXT("carvePos")));
    Wire(Read(Graph, TEXT("ChainDirection")), Pin(Dig, TEXT("carveDirection")));
    Wire(Pin(Hit, TEXT("Material")), Pin(Dig, TEXT("TerrainMaterial")));
    Pin(Dig, TEXT("isSpecial"))->DefaultValue = TEXT("false");
}
