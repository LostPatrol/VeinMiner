// Generate a bounded, host-side Blueprint traversal of sampled same-material cells.

// Keep the probe limited to the original fixture's sample scale and maximum work.
constexpr TCHAR LastSample[] = TEXT("12288");
constexpr TCHAR DefaultMemberLimit[] = TEXT("320");
constexpr TCHAR StockMemberLimit[] = TEXT("1024");
constexpr TCHAR UpperMemberLimit[] = TEXT("2048");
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
    auto* ClearFrontier = VectorArray(Graph, TEXT("Array_Clear"), TEXT("ScanFrontier"), When(Graph, Then(Reset), Valid(Graph, Ore)));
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
    auto* Limit = Call(Graph, Math::StaticClass(), TEXT("Clamp"));
    Wire(Read(Graph, TEXT("MaxChainCells")), Pin(Limit, TEXT("Value")));
    Pin(Limit, TEXT("Min"))->DefaultValue = TEXT("1");
    Pin(Limit, TEXT("Max"))->DefaultValue = UpperMemberLimit;
    auto* BelowLimit = Call(Graph, Math::StaticClass(), TEXT("Less_IntInt"));
    Wire(MatchLength, Pin(BelowLimit, TEXT("A")));
    Wire(Out(Limit), Pin(BelowLimit, TEXT("B")));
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
