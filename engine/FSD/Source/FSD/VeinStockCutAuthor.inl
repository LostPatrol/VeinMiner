// Fit one rounded stock collider at a time to the connected, pre-hit ore samples.

// This centered DRG mesh has a 50 cm radius and usable geometry in Shipping.
constexpr TCHAR StockSpherePath[] = TEXT("/Game/Art/BasicArtAssets/Primitives/SM_Prim_GeoSphere_03segments.SM_Prim_GeoSphere_03segments");
// Gather neighbors near the outermost point, then fit a smaller group around their center.
constexpr TCHAR StockNeighborhood[] = TEXT("100.0");
// Three 24 cm lattice steps. Clamp the center shift to keep the seed in every group.
constexpr TCHAR StockGroupRadius[] = TEXT("72.0");
// Cover the lattice fringe and the small inset of the sphere's triangular faces.
constexpr TCHAR StockMargin[] = TEXT("24.0");
// Leave a little more room for replicated aim and for retries over remaining samples.
constexpr TCHAR GuestMargin[] = TEXT("29.0");
// Convert the fitted world radius to a uniform mesh scale.
constexpr TCHAR StockRadiusToScale[] = TEXT("0.02");

// Leave ScanMatches intact for the final removal check.
void StockCutMembers(UBlueprint* BP)
{
    FEdGraphPinType Round;
    Round.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockCutRound"), Round));
    FEdGraphPinType Radius;
    Radius.PinCategory = K2::PC_Float;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockRadius"), Radius));
    FEdGraphPinType Points;
    Points.PinCategory = K2::PC_Struct;
    Points.PinSubCategoryObject = TBaseStructure<FVector>::Get();
    Points.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockPending"), Points));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockGroup"), Points));
}

// Detect the first pass so overlapping cuts still cover the pre-break vein footprint.
UEdGraphPin* FirstStockRound(UEdGraph* Graph)
{
    auto* Match = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_IntInt"));
    Wire(Read(Graph, TEXT("StockCutRound")), Pin(Match, TEXT("A")));
    return Out(Match);
}

// Split points by their distance to a fixed center, in centimeters.
UK2Node_IfThenElse* InsideStockRadius(UEdGraph* Graph, UK2Node_MacroInstance* Loop, UEdGraphPin* Center,
    const TCHAR* Radius, UEdGraphPin*& Distance)
{
    auto* Gap = Call(Graph, Math::StaticClass(), TEXT("Vector_Distance"));
    Wire(Center, Pin(Gap, TEXT("V1")));
    Wire(Pin(Loop, TEXT("Array Element")), Pin(Gap, TEXT("V2")));
    Distance = Out(Gap);
    auto* Close = Call(Graph, Math::StaticClass(), TEXT("LessEqual_FloatFloat"));
    Wire(Distance, Pin(Close, TEXT("A")));
    Pin(Close, TEXT("B"))->DefaultValue = Radius;
    auto* Branch = Node<UK2Node_IfThenElse>(Graph);
    Branch->AllocateDefaultPins();
    Wire(Pin(Loop, TEXT("LoopBody")), Pin(Branch, TEXT("execute")));
    Wire(Out(Close), Pin(Branch, TEXT("Condition")));
    return Branch;
}

// Work from the far end inward. Fit only the next cut so bends do not create rows of tiny boxes.
UEdGraphPin* FitStockGroup(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Pending = Read(Graph, TEXT("StockPending"));
    auto* Last = VectorArray(Graph, TEXT("Array_Get"), TEXT("StockPending"));
    Wire(Out(VectorArray(Graph, TEXT("Array_LastIndex"), TEXT("StockPending"))), Pin(Last, TEXT("Index")));
    auto* Seed = Pin(Last, TEXT("Item"));
    auto* Clear = VectorArray(Graph, TEXT("Array_Clear"), TEXT("StockGroup"), Exec);
    auto* Gather = ForEachMapping(Graph, Then(Clear), Pending);
    UEdGraphPin* Distance = nullptr;
    auto* Near = InsideStockRadius(Graph, Gather, Seed, StockNeighborhood, Distance);
    auto* Collect = VectorArray(Graph, TEXT("Array_Add"), TEXT("StockGroup"), Then(Near));
    Wire(Pin(Gather, TEXT("Array Element")), Pin(Collect, TEXT("NewItem")));

    auto* Average = Call(Graph, Math::StaticClass(), TEXT("GetVectorArrayAverage"));
    Wire(Read(Graph, TEXT("StockGroup")), Pin(Average, TEXT("Vectors")));
    auto* Shift = Call(Graph, Math::StaticClass(), TEXT("Subtract_VectorVector"));
    Wire(Out(Average), Pin(Shift, TEXT("A")));
    Wire(Seed, Pin(Shift, TEXT("B")));
    auto* Clamp = Call(Graph, Math::StaticClass(), TEXT("Vector_ClampSizeMax"));
    Wire(Out(Shift), Pin(Clamp, TEXT("A")));
    // A small inset keeps the seed inside even at large world coordinates.
    Pin(Clamp, TEXT("Max"))->DefaultValue = TEXT("71.0");
    auto* Center = Store(Graph, Pin(Gather, TEXT("Completed")), TEXT("ScanCurrent"), AddPosition(Graph, Seed, Out(Clamp)));

    // Reuse the temporary array for uncovered points and shrink the cut around narrow tips.
    auto* Reset = StoreLiteral(Graph, Center, TEXT("StockRadius"), TEXT("0.0"));
    auto* Empty = VectorArray(Graph, TEXT("Array_Clear"), TEXT("StockGroup"), Reset);
    auto* Fit = ForEachMapping(Graph, Then(Empty), Pending);
    auto* Inside = InsideStockRadius(Graph, Fit, Read(Graph, TEXT("ScanCurrent")), StockGroupRadius, Distance);
    auto* Farthest = Call(Graph, Math::StaticClass(), TEXT("FMax"));
    Wire(Distance, Pin(Farthest, TEXT("A")));
    Wire(Read(Graph, TEXT("StockRadius")), Pin(Farthest, TEXT("B")));
    Store(Graph, Then(Inside), TEXT("StockRadius"), Out(Farthest));
    auto* Keep = VectorArray(Graph, TEXT("Array_Add"), TEXT("StockGroup"), Pin(Inside, TEXT("else")));
    Wire(Pin(Fit, TEXT("Array Element")), Pin(Keep, TEXT("NewItem")));
    auto* Replace = Store(Graph, Pin(Fit, TEXT("Completed")), TEXT("StockPending"), Read(Graph, TEXT("StockGroup")));
    auto* Count = Call(Graph, Math::StaticClass(), TEXT("Subtract_IntInt"));
    Wire(Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("ScanMatches"))), Pin(Count, TEXT("A")));
    Wire(Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("StockPending"))), Pin(Count, TEXT("B")));
    return Store(Graph, Replace, TEXT("ChainCursor"), Out(Count));
}

// Use a stock mesh reference so vanilla clients replay the same cut.
UEdGraphPin* ApplyStockCut(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Point,
    bool Guest)
{
    auto* Path = Call(Graph, System::StaticClass(), TEXT("MakeSoftObjectPath"));
    Pin(Path, TEXT("PathString"))->DefaultValue = StockSpherePath;
    auto* Reference = Call(Graph, System::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
    Wire(Out(Path), Pin(Reference, TEXT("SoftObjectPath")));
    auto* Load = Call(Graph, System::StaticClass(), TEXT("LoadAsset_Blocking"), Exec);
    Wire(Out(Reference), Pin(Load, TEXT("Asset")));
    auto* Mesh = Node<UK2Node_DynamicCast>(Graph);
    Mesh->TargetType = UStaticMesh::StaticClass();
    Mesh->SetPurity(true);
    Mesh->AllocateDefaultPins();
    Wire(Out(Load), Mesh->GetCastSourcePin());
    auto* Radius = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Read(Graph, TEXT("StockRadius")), Pin(Radius, TEXT("A")));
    Pin(Radius, TEXT("B"))->DefaultValue = Guest ? GuestMargin : StockMargin;
    auto* Width = Call(Graph, Math::StaticClass(), TEXT("Multiply_FloatFloat"));
    Wire(Out(Radius), Pin(Width, TEXT("A")));
    Pin(Width, TEXT("B"))->DefaultValue = StockRadiusToScale;
    auto* Scale = Call(Graph, Math::StaticClass(), TEXT("MakeVector"));
    for (const auto* Axis : {TEXT("X"), TEXT("Y"), TEXT("Z")}) Wire(Out(Width), Pin(Scale, Axis));
    auto* Transform = Call(Graph, Math::StaticClass(), TEXT("MakeTransform"));
    Wire(Point, Pin(Transform, TEXT("Location")));
    Wire(Out(Scale), Pin(Transform, TEXT("Scale")));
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
    auto* Rewind = StoreLiteral(Graph, Restart, TEXT("ChainCursor"), TEXT("0"));
    // A retry covers just the remaining sample and its immediate fringe.
    StoreLiteral(Graph, Rewind, TEXT("StockRadius"), TEXT("8.0"));
    return StoreLiteral(Graph, Pin(Finish, TEXT("else")), TEXT("ChainActive"), TEXT("false"));
}
