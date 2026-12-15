// Generate a bounded, host-side Blueprint traversal of sampled same-material cells.

// Keep the probe limited to the original fixture's sample scale and maximum work.
constexpr TCHAR LastSample[] = TEXT("12288");
constexpr TCHAR DefaultMemberLimit[] = TEXT("320");
constexpr TCHAR StockMemberLimit[] = TEXT("1024");
constexpr TCHAR UpperMemberLimit[] = TEXT("2048");
constexpr TCHAR LargeMemberLimit[] = TEXT("16384");
constexpr TCHAR ScanPageSize[] = TEXT("1024"); // Includes misses.
constexpr TCHAR PointRayLength[] = TEXT("0.2");
constexpr const TCHAR* NeighborOffsets[] = {
    TEXT("28,0,0"), TEXT("-28,0,0"), TEXT("0,28,0"),
    TEXT("0,-28,0"), TEXT("0,0,28"), TEXT("0,0,-28")
};
// Sample more densely for the stock writer, whose finer cuts can overlap neighboring points.
constexpr const TCHAR* StockNeighborOffsets[] = {
    TEXT("24,0,0"), TEXT("-24,0,0"), TEXT("0,24,0"),
    TEXT("0,-24,0"), TEXT("0,0,24"), TEXT("0,0,-24")
};

// Define the probe's input fields and reusable frontier/result arrays.
void TopologyMembers(UBlueprint* BP, bool StockOnly = false)
{
    FEdGraphPinType Trigger;
    Trigger.PinCategory = K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanRequested"), Trigger));

    FEdGraphPinType Ore;
    Ore.PinCategory = K2::PC_Object;
    Ore.PinSubCategoryObject = UTerrainMaterial::StaticClass();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanOre"), Ore));

    FEdGraphPinType Count;
    Count.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("MaxChainCells"), Count, StockOnly ? StockMemberLimit : DefaultMemberLimit));

    FEdGraphPinType Vector;
    Vector.PinCategory = K2::PC_Struct;
    Vector.PinSubCategoryObject = TBaseStructure<FVector>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanSeed"), Vector));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanCurrent"), Vector));
    if (StockOnly)
    {
        check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LargeVeins"), Trigger));
        check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("LargeScan"), Trigger));
        check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanOffset"), Count));
        check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanLimit"), Count));
        Vector.ContainerType = EPinContainerType::Set;
        check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanVisited"), Vector));
    }
    Vector.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanFrontier"), Vector));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("ScanMatches"), Vector));
}

// Connect one of the scratch arrays to a standard Kismet array operation.
UK2Node_CallFunction* VectorArray(UEdGraph* Graph, const TCHAR* Operation, const TCHAR* Array,
    UEdGraphPin* Exec = nullptr)
{
    auto* Result = Call(Graph, UKismetArrayLibrary::StaticClass(), Operation, Exec);
    Wire(Read(Graph, Array), Pin(Result, TEXT("TargetArray")));
    return Result;
}

// Add a point or relative offset, keeping exact duplicate lattice offsets out of the queue.
UEdGraphPin* AddSample(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Array, UEdGraphPin* Value,
    const TCHAR* Default = TEXT("0,0,0"))
{
    auto* Add = VectorArray(Graph, TEXT("Array_AddUnique"), Array, Exec);
    if (Value) Wire(Value, Pin(Add, TEXT("NewItem")));
    else Pin(Add, TEXT("NewItem"))->DefaultValue = Default;
    return Then(Add);
}

// Use the engine macro to exit as soon as the frontier is exhausted or capped.
UK2Node_MacroInstance* ScanLoop(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Macros = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
    check(Macros);
    auto** Definition = Macros->MacroGraphs.FindByPredicate([](const UEdGraph* Item) {
        return Item && Item->GetFName() == TEXT("ForLoopWithBreak");
    });
    check(Definition);
    auto* Result = Node<UK2Node_MacroInstance>(Graph);
    Result->SetMacroGraph(*Definition);
    Result->AllocateDefaultPins();
    Wire(Exec, Pin(Result, TEXT("Execute")));
    Pin(Result, TEXT("LastIndex"))->DefaultValue = LastSample;
    return Result;
}

// Describe a sampled point using the same short ray as the terrain control probe.
UEdGraphPin* SampleOre(UEdGraph* Graph, UEdGraphPin* Terrain, UEdGraphPin* Point, UEdGraphPin* Expected)
{
    auto* Direction = Call(Graph, Math::StaticClass(), TEXT("MakeVector"));
    Pin(Direction, TEXT("X"))->DefaultValue = TEXT("1.0");
    auto* Probe = Ray(Graph, Terrain, Point, Out(Direction), PointRayLength, ELandscapeCellFilter::Any);
    auto* Hit = Break(Graph, FCSGRaycastHitInfo::StaticStruct(), Pin(Probe, TEXT("HitInfo")));
    auto* Same = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    Wire(Material(Graph, Terrain, Pin(Hit, TEXT("Material"))), Pin(Same, TEXT("A")));
    Wire(Expected, Pin(Same, TEXT("B")));
    auto* Both = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Out(Probe), Pin(Both, TEXT("A")));
    Wire(Out(Same), Pin(Both, TEXT("B")));
    return Out(Both);
}

// Read relative grid offsets as exact vector additions to a fixed seed point.
UEdGraphPin* AddPosition(UEdGraph* Graph, UEdGraphPin* Left, UEdGraphPin* Right, const TCHAR* Offset = nullptr)
{
    auto* Add = Call(Graph, Math::StaticClass(), TEXT("Add_VectorVector"));
    Wire(Left, Pin(Add, TEXT("A")));
    if (Right) Wire(Right, Pin(Add, TEXT("B")));
    else Pin(Add, TEXT("B"))->DefaultValue = Offset;
    return Out(Add);
}

// Keep the queue in breadth-first order. Hash only exact integer offsets from the seed.
UK2Node_CallFunction* VisitedSet(UEdGraph* Graph, const TCHAR* Operation, UEdGraphPin* Exec = nullptr)
{
    auto* Result = Call(Graph, UBlueprintSetLibrary::StaticClass(), Operation, Exec);
    Wire(Read(Graph, TEXT("ScanVisited")), Pin(Result, TEXT("TargetSet")));
    return Result;
}

void ExpandFrontier(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Point, UEdGraphPin* Current)
{
    auto* Match = VectorArray(Graph, TEXT("Array_Add"), TEXT("ScanMatches"), Exec);
    Wire(Point, Pin(Match, TEXT("NewItem")));
    auto* Directions = Node<UK2Node_ExecutionSequence>(Graph);
    Directions->AllocateDefaultPins();
    for (int32 I = 2; I < 6; ++I) Directions->AddInputPin();
    Wire(Then(Match), Pin(Directions, TEXT("execute")));
    for (int32 I = 0; I < 6; ++I)
    {
        auto* Next = AddPosition(Graph, Current, nullptr, StockNeighborOffsets[I]);
        auto* Contains = VisitedSet(Graph, TEXT("Set_Contains"));
        Wire(Next, Pin(Contains, TEXT("ItemToFind")));
        auto* Seen = When(Graph, Directions->GetThenPinGivenIndex(I), Out(Contains));
        auto* Mark = VisitedSet(Graph, TEXT("Set_Add"), Pin(Seen->GetOwningNode(), TEXT("else")));
        Wire(Next, Pin(Mark, TEXT("NewItem")));
        auto* AppendOffset = VectorArray(Graph, TEXT("Array_Add"), TEXT("ScanFrontier"), Then(Mark));
        Wire(Next, Pin(AppendOffset, TEXT("NewItem")));
    }
}

// Expand six face-connected neighbors only after confirming the current material.
void RunTopology(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UClass* SaveClass, bool StockOnly = false)
{
    auto* Requested = When(Graph, Exec, Read(Graph, TEXT("ScanRequested")));
    auto* Reset = Node<UK2Node_VariableSet>(Graph);
    Reset->VariableReference.SetSelfMember(TEXT("ScanRequested"));
    Reset->AllocateDefaultPins();
    Wire(Requested, Pin(Reset, TEXT("execute")));
    Pin(Reset, TEXT("ScanRequested"))->DefaultValue = TEXT("false");
    auto* Ore = Read(Graph, TEXT("ScanOre"));
    auto* Start = When(Graph, Then(Reset), Valid(Graph, Ore));
    auto* Limit = Call(Graph, Math::StaticClass(), TEXT("Clamp"));
    Wire(Read(Graph, TEXT("MaxChainCells")), Pin(Limit, TEXT("Value")));
    Pin(Limit, TEXT("Min"))->DefaultValue = TEXT("1");
    Pin(Limit, TEXT("Max"))->DefaultValue = UpperMemberLimit;
    if (StockOnly)
    {
        // A new aim replaces any unfinished scan. Freeze the host policy for this snapshot.
        Start = StoreLiteral(Graph, Start, TEXT("ScanOffset"), TEXT("0"));
        Start = Store(Graph, Start, TEXT("LargeScan"), Read(Graph, TEXT("LargeVeins")));
        auto* Cap = Call(Graph, Math::StaticClass(), TEXT("SelectInt"));
        Pin(Cap, TEXT("A"))->DefaultValue = LargeMemberLimit;
        Wire(Out(Limit), Pin(Cap, TEXT("B")));
        Wire(Read(Graph, TEXT("LargeScan")), Pin(Cap, TEXT("bPickA")));
        Start = Store(Graph, Start, TEXT("ScanLimit"), Out(Cap));
    }
    auto* ClearFrontier = VectorArray(Graph, TEXT("Array_Clear"), TEXT("ScanFrontier"), Start);
    auto* ClearMatches = VectorArray(Graph, TEXT("Array_Clear"), TEXT("ScanMatches"), Then(ClearFrontier));
    auto* Begin = Then(ClearMatches);
    if (StockOnly)
    {
        auto* Clear = VisitedSet(Graph, TEXT("Set_Clear"), Begin);
        auto* Seed = VisitedSet(Graph, TEXT("Set_Add"), Then(Clear));
        Pin(Seed, TEXT("NewItem"))->DefaultValue = TEXT("0,0,0");
        Begin = Then(Seed);
    }
    auto* Loop = ScanLoop(Graph, AddSample(Graph, Begin, TEXT("ScanFrontier"), nullptr));

    auto* FrontierLength = Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("ScanFrontier")));
    auto* MatchLength = Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("ScanMatches")));
    auto* HasNext = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(Pin(Loop, TEXT("Index")), Pin(HasNext, TEXT("A")));
    Wire(FrontierLength, Pin(HasNext, TEXT("B")));
    auto* BelowLimit = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(MatchLength, Pin(BelowLimit, TEXT("A")));
    Wire(StockOnly ? Read(Graph, TEXT("ScanLimit")) : Out(Limit), Pin(BelowLimit, TEXT("B")));
    if (StockOnly)
    {
        // Only the host traverses. Keep the queue alive if the first swing lands mid-scan.
        auto* Offset = Read(Graph, TEXT("ScanOffset"));
        auto* Partial = Call(Graph, Math::StaticClass(), TEXT("Greater_IntInt"));
        Wire(Offset, Pin(Partial, TEXT("A")));
        auto* Resume = When(Graph, Pin(Requested->GetOwningNode(), TEXT("else")), Out(Partial));
        auto* Needed = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
        Wire(Read(Graph, TEXT("ArmedForBreak")), Pin(Needed, TEXT("A")));
        Wire(Read(Graph, TEXT("AwaitingRemoval")), Pin(Needed, TEXT("B")));
        auto* Active = When(Graph, Resume, Out(Needed));
        StoreLiteral(Graph, Pin(Active->GetOwningNode(), TEXT("else")), TEXT("ScanOffset"), TEXT("0"));
        Wire(Active, Pin(Loop, TEXT("Execute")));
        Wire(Offset, Pin(Loop, TEXT("FirstIndex")));
        auto* Size = Call(Graph, Math::StaticClass(), TEXT("SelectInt"));
        Pin(Size, TEXT("A"))->DefaultValue = ScanPageSize;
        Pin(Size, TEXT("B"))->DefaultValue = LastSample;
        Wire(Read(Graph, TEXT("LargeScan")), Pin(Size, TEXT("bPickA")));
        auto* Stop = Call(Graph, Math::StaticClass(), TEXT("Add_IntInt"));
        Wire(Offset, Pin(Stop, TEXT("A")));
        Wire(Out(Size), Pin(Stop, TEXT("B")));
        auto* Last = Call(Graph, Math::StaticClass(), TEXT("Subtract_IntInt"));
        Wire(Out(Stop), Pin(Last, TEXT("A")));
        Pin(Last, TEXT("B"))->DefaultValue = TEXT("1");
        Wire(Out(Last), Pin(Loop, TEXT("LastIndex")));
        auto* Unvisited = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
        Wire(Out(Stop), Pin(Unvisited, TEXT("A")));
        Wire(FrontierLength, Pin(Unvisited, TEXT("B")));
        auto* More = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
        Wire(Out(Unvisited), Pin(More, TEXT("A")));
        Wire(Out(BelowLimit), Pin(More, TEXT("B")));
        auto* NextPage = Call(Graph, Math::StaticClass(), TEXT("SelectInt"));
        Wire(Out(Stop), Pin(NextPage, TEXT("A")));
        Wire(Out(More), Pin(NextPage, TEXT("bPickA")));
        Store(Graph, Pin(Loop, TEXT("Completed")), TEXT("ScanOffset"), Out(NextPage));
    }
    auto* Continue = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Out(HasNext), Pin(Continue, TEXT("A")));
    Wire(Out(BelowLimit), Pin(Continue, TEXT("B")));
    auto* Next = Node<UK2Node_IfThenElse>(Graph);
    Next->AllocateDefaultPins();
    Wire(Pin(Loop, TEXT("LoopBody")), Pin(Next, TEXT("execute")));
    Wire(Out(Continue), Pin(Next, TEXT("Condition")));
    Wire(Pin(Next, TEXT("else")), Pin(Loop, TEXT("Break")));

    auto* Get = VectorArray(Graph, TEXT("Array_Get"), TEXT("ScanFrontier"));
    Wire(Pin(Loop, TEXT("Index")), Pin(Get, TEXT("Index")));
    auto* Current = Read(Graph, TEXT("ScanCurrent"));
    auto* Stored = Store(Graph, Then(Next), TEXT("ScanCurrent"), Pin(Get, TEXT("Item")));
    auto* Point = AddPosition(Graph, Read(Graph, TEXT("ScanSeed")), Current);
    auto* Mine = When(Graph, Stored, SampleOre(Graph, Terrain, Point, Ore));
    if (StockOnly)
    {
        ExpandFrontier(Graph, Mine, Point, Current);
    }
    else
    {
        auto* Add = AddSample(Graph, Mine, TEXT("ScanMatches"), Point);
        for (const auto* Offset : NeighborOffsets)
        {
            Add = AddSample(Graph, Add, TEXT("ScanFrontier"), AddPosition(Graph, Current, nullptr, Offset));
        }
    }

    auto* MatchCount = TextValue(Graph, MatchLength, TEXT("Conv_IntToString"), TEXT("InInt"));
    auto* TotalCount = TextValue(Graph, FrontierLength, TEXT("Conv_IntToString"), TEXT("InInt"));
    auto* Label = Append(Graph, nullptr, TEXT("VM_topology_matching-"), MatchCount);
    Label = Append(Graph, Append(Graph, Label, TEXT("_frontier-")), nullptr, TotalCount);
    if (SaveClass) Record(Graph, Pin(Loop, TEXT("Completed")), SaveClass, Label);
}
