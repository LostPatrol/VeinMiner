// Build the stock terrain writer for mixed-install lobbies.

// Use an existing stock cube so every client can deserialize the collider operation.
constexpr TCHAR StockCubePath[] = TEXT("/Game/Art/Carvers/SM_Carver_Cube_01.SM_Carver_Cube_01");
// The stock cube's pivot is at its base, 50 cm below its local bounds center.
constexpr TCHAR StockCubePivotOffset[] = TEXT("0,0,-50");
// Cover the fringe of each 24 cm sample and keep the retry smaller than a normal swing.
constexpr const TCHAR* StockCutScale = TEXT("0.48");
constexpr const TCHAR* StockRetryScale = TEXT("0.54");
// Cover the outer cells around the guest snapshot, including edges whose centers have already gone.
constexpr const TCHAR* GuestCutScale = TEXT("0.64");
constexpr const TCHAR* GuestRetryScale = TEXT("0.72");

// Track merged spans and the retry pass independently of the input logic.
void StockCutMembers(UBlueprint* BP)
{
    FEdGraphPinType Round;
    Round.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockNeighbor"), Round));
    FEdGraphPinType Spans;
    Spans.PinCategory = K2::PC_Struct;
    Spans.PinSubCategoryObject = TBaseStructure<FVector>::Get();
    Spans.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockSpans"), Spans));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockCutRound"), Round));
}

// Detect the first pass so overlapping cuts still cover the pre-break vein footprint.
UEdGraphPin* FirstStockRound(UEdGraph* Graph)
{
    auto* Match = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_IntInt"));
    Wire(Read(Graph, TEXT("StockCutRound")), Pin(Match, TEXT("A")));
    return Out(Match);
}

// Span is the distance between extreme sample centers. Negative spans mark consumed boxes.
UEdGraphPin* StockSpan(UEdGraph* Graph, UEdGraphPin* Index)
{
    auto* Item = VectorArray(Graph, TEXT("Array_Get"), TEXT("StockSpans"));
    Wire(Index, Pin(Item, TEXT("Index")));
    return Pin(Item, TEXT("Item"));
}

// Mask off the axis along which the neighboring box is being joined.
UEdGraphPin* StockComponents(UEdGraph* Graph, UEdGraphPin* Value, const TCHAR* Mask)
{
    auto* Product = Call(Graph, Math::StaticClass(), TEXT("Multiply_VectorVector"));
    Wire(Value, Pin(Product, TEXT("A")));
    Pin(Product, TEXT("B"))->DefaultValue = Mask;
    return Out(Product);
}

// Join only face-adjacent boxes with equal cross sections, preserving gaps and bends.
UEdGraphPin* MergeStockAxis(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Axis, const TCHAR* Across,
    const TCHAR* Step)
{
    auto* Rows = ForEachMapping(Graph, Exec, Read(Graph, TEXT("ScanMatches")));
    auto* Index = Pin(Rows, TEXT("Array Index"));
    auto* Span = StockSpan(Graph, Index);
    auto* Min = Call(Graph, Math::StaticClass(), TEXT("GetMinElement"));
    Wire(Span, Pin(Min, TEXT("A")));
    auto* Active = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_FloatFloat"));
    Wire(Out(Min), Pin(Active, TEXT("A")));
    auto* Walk = ScanLoop(Graph, When(Graph, Pin(Rows, TEXT("LoopBody")), Out(Active)));
    auto* Last = AddPosition(Graph, Pin(Rows, TEXT("Array Element")), StockComponents(Graph, Span, Axis));
    auto* Neighbor = VectorArray(Graph, TEXT("Array_Find"), TEXT("ScanMatches"));
    Wire(AddPosition(Graph, Last, nullptr, Step), Pin(Neighbor, TEXT("ItemToFind")));
    auto* Search = Store(Graph, Pin(Walk, TEXT("LoopBody")), TEXT("StockNeighbor"), Out(Neighbor));
    auto* OtherIndex = Read(Graph, TEXT("StockNeighbor"));
    auto* Exists = Call(Graph, Math::StaticClass(), TEXT("GreaterEqual_IntInt"));
    Wire(OtherIndex, Pin(Exists, TEXT("A")));
    auto* Found = Node<UK2Node_IfThenElse>(Graph);
    Found->AllocateDefaultPins();
    Wire(Search, Pin(Found, TEXT("execute")));
    Wire(Out(Exists), Pin(Found, TEXT("Condition")));
    Wire(Pin(Found, TEXT("else")), Pin(Walk, TEXT("Break")));

    auto* Other = StockSpan(Graph, OtherIndex);
    auto* Same = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_VectorVector"));
    Wire(StockComponents(Graph, Span, Across), Pin(Same, TEXT("A")));
    Wire(StockComponents(Graph, Other, Across), Pin(Same, TEXT("B")));
    auto* Match = Node<UK2Node_IfThenElse>(Graph);
    Match->AllocateDefaultPins();
    Wire(Then(Found), Pin(Match, TEXT("execute")));
    Wire(Out(Same), Pin(Match, TEXT("Condition")));
    Wire(Pin(Match, TEXT("else")), Pin(Walk, TEXT("Break")));
    auto* Grow = VectorArray(Graph, TEXT("Array_Set"), TEXT("StockSpans"), Then(Match));
    Wire(Index, Pin(Grow, TEXT("Index")));
    auto* Combined = AddPosition(Graph, Span, StockComponents(Graph, Other, Axis));
    Wire(AddPosition(Graph, Combined, nullptr, Step), Pin(Grow, TEXT("Item")));
    auto* Used = VectorArray(Graph, TEXT("Array_Set"), TEXT("StockSpans"), Then(Grow));
    Wire(OtherIndex, Pin(Used, TEXT("Index")));
    Pin(Used, TEXT("Item"))->DefaultValue = TEXT("-1,-1,-1");
    return Pin(Rows, TEXT("Completed"));
}

// Compact only after an actual break. Aiming at a new surface never pays this cost.
UEdGraphPin* PlanStockCuts(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Clear = VectorArray(Graph, TEXT("Array_Clear"), TEXT("StockSpans"), Exec);
    auto* Size = VectorArray(Graph, TEXT("Array_Resize"), TEXT("StockSpans"), Then(Clear));
    Wire(Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("ScanMatches"))), Pin(Size, TEXT("Size")));
    auto* X = MergeStockAxis(Graph, Then(Size), TEXT("1,0,0"), TEXT("0,1,1"), StockNeighborOffsets[0]);
    auto* Y = MergeStockAxis(Graph, X, TEXT("0,1,0"), TEXT("1,0,1"), StockNeighborOffsets[2]);
    return MergeStockAxis(Graph, Y, TEXT("0,0,1"), TEXT("1,1,0"), StockNeighborOffsets[4]);
}

// Use a stock mesh reference so vanilla clients replay the same cut.
UEdGraphPin* ApplyStockCut(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Point,
    UEdGraphPin* Span, bool Guest)
{
    auto* Path = Call(Graph, System::StaticClass(), TEXT("MakeSoftObjectPath"));
    Pin(Path, TEXT("PathString"))->DefaultValue = StockCubePath;
    auto* Reference = Call(Graph, System::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
    Wire(Out(Path), Pin(Reference, TEXT("SoftObjectPath")));
    auto* Load = Call(Graph, System::StaticClass(), TEXT("LoadAsset_Blocking"), Exec);
    Wire(Out(Reference), Pin(Load, TEXT("Asset")));
    auto* Mesh = Node<UK2Node_DynamicCast>(Graph);
    Mesh->TargetType = UStaticMesh::StaticClass();
    Mesh->SetPurity(true);
    Mesh->AllocateDefaultPins();
    Wire(Out(Load), Mesh->GetCastSourcePin());
    auto* Width = Call(Graph, Math::StaticClass(), TEXT("SelectFloat"));
    Pin(Width, TEXT("A"))->DefaultValue = Guest ? GuestCutScale : StockCutScale;
    Pin(Width, TEXT("B"))->DefaultValue = Guest ? GuestRetryScale : StockRetryScale;
    Wire(FirstStockRound(Graph), Pin(Width, TEXT("bPickA")));
    auto* Scale = Call(Graph, Math::StaticClass(), TEXT("MakeVector"));
    for (const auto* Axis : {TEXT("X"), TEXT("Y"), TEXT("Z")}) Wire(Out(Width), Pin(Scale, Axis));
    auto* BaseOffset = Call(Graph, Math::StaticClass(), TEXT("Multiply_VectorFloat"));
    Pin(BaseOffset, TEXT("A"))->DefaultValue = StockCubePivotOffset;
    Wire(Out(Width), Pin(BaseOffset, TEXT("B")));
    auto* Transform = Call(Graph, Math::StaticClass(), TEXT("MakeTransform"));
    // The stock mesh pivot is centered on its bottom face, so only X and Y shift.
    auto* Base = AddPosition(Graph, Point, Out(BaseOffset));
    Wire(AddPosition(Graph, Base, StockComponents(Graph, Span, TEXT("0.5,0.5,0"))), Pin(Transform, TEXT("Location")));
    // The native mesh has a 100 cm side at unit scale.
    auto* Extra = StockComponents(Graph, Span, TEXT("0.01,0.01,0.01"));
    Wire(AddPosition(Graph, Out(Scale), Extra), Pin(Transform, TEXT("Scale")));
    auto* Carve = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("CarveWithMeshUsingTransform"),
        When(Graph, Then(Load), Valid(Graph, Mesh->GetCastResultPin())), Terrain);
    Wire(Mesh->GetCastResultPin(), Pin(Carve, TEXT("StaticMesh")));
    // Leave Material null to carve real air. Explicit TM_Empty writes a filled black cell.
    Wire(Out(Transform), Pin(Carve, TEXT("Transform")));
    Pin(Carve, TEXT("CarveFilter"))->DefaultValue = TEXT("ReplaceSolid");
    // The batch credits the miner directly and spawns only the unaccepted remainder.
    Pin(Carve, TEXT("Precious"))->DefaultValue = TEXT("Ignore");
    Pin(Carve, TEXT("CarverSize"))->DefaultValue = TEXT("CARVE_CELL_SIZE_25");
    return Then(Carve);
}

// Finish the retry pass or revisit the same snapshot once to clear any remaining samples.
UEdGraphPin* AdvanceStockRound(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Finish = Node<UK2Node_IfThenElse>(Graph);
    Finish->AllocateDefaultPins();
    Wire(Exec, Pin(Finish, TEXT("execute")));
    Wire(FirstStockRound(Graph), Pin(Finish, TEXT("Condition")));
    auto* Restart = StoreLiteral(Graph, Then(Finish), TEXT("StockCutRound"), TEXT("1"));
    StoreLiteral(Graph, Restart, TEXT("ChainCursor"), TEXT("0"));
    return StoreLiteral(Graph, Pin(Finish, TEXT("else")), TEXT("ChainActive"), TEXT("false"));
}
