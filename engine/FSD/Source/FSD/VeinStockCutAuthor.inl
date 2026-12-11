// Build the experimental stock-only terrain writer for mixed-install lobbies.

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

// Track additional passes independently of the normal break and input logic.
void StockCutMembers(UBlueprint* BP)
{
    FEdGraphPinType Round;
    Round.PinCategory = K2::PC_Int;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("StockCutRound"), Round));
}

// Detect the first pass so overlapping cuts still cover the pre-break vein footprint.
UEdGraphPin* FirstStockRound(UEdGraph* Graph)
{
    auto* Match = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_IntInt"));
    Wire(Read(Graph, TEXT("StockCutRound")), Pin(Match, TEXT("A")));
    return Out(Match);
}

// Use a stock mesh reference, stock terrain material and original collider operation parameters.
UEdGraphPin* ApplyStockCut(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Point,
    bool SettleGuest = false)
{
    auto* Empty = Read(Graph, TEXT("EmptyTerrainMaterial"), ADeepCSGWorld::StaticClass(), Terrain);
    auto* Path = Call(Graph, System::StaticClass(), TEXT("MakeSoftObjectPath"));
    Pin(Path, TEXT("PathString"))->DefaultValue = StockCubePath;
    auto* Reference = Call(Graph, System::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
    Wire(Out(Path), Pin(Reference, TEXT("SoftObjectPath")));
    auto* Load = Call(Graph, System::StaticClass(), TEXT("LoadAsset_Blocking"), When(Graph, Exec, Valid(Graph, Empty)));
    Wire(Out(Reference), Pin(Load, TEXT("Asset")));
    auto* Mesh = Node<UK2Node_DynamicCast>(Graph);
    Mesh->TargetType = UStaticMesh::StaticClass();
    Mesh->SetPurity(true);
    Mesh->AllocateDefaultPins();
    Wire(Out(Load), Mesh->GetCastSourcePin());
    auto* Width = Call(Graph, Math::StaticClass(), TEXT("SelectFloat"));
    Pin(Width, TEXT("A"))->DefaultValue = SettleGuest ? GuestCutScale : StockCutScale;
    Pin(Width, TEXT("B"))->DefaultValue = SettleGuest ? GuestRetryScale : StockRetryScale;
    Wire(FirstStockRound(Graph), Pin(Width, TEXT("bPickA")));
    auto* Scale = Call(Graph, Math::StaticClass(), TEXT("MakeVector"));
    for (const auto* Axis : {TEXT("X"), TEXT("Y"), TEXT("Z")}) Wire(Out(Width), Pin(Scale, Axis));
    auto* BaseOffset = Call(Graph, Math::StaticClass(), TEXT("Multiply_VectorFloat"));
    Pin(BaseOffset, TEXT("A"))->DefaultValue = StockCubePivotOffset;
    Wire(Out(Width), Pin(BaseOffset, TEXT("B")));
    auto* Transform = Call(Graph, Math::StaticClass(), TEXT("MakeTransform"));
    Wire(AddPosition(Graph, Point, Out(BaseOffset)), Pin(Transform, TEXT("Location")));
    Wire(Out(Scale), Pin(Transform, TEXT("Scale")));
    auto* Carve = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("CarveWithMeshUsingTransform"),
        When(Graph, Then(Load), Valid(Graph, Mesh->GetCastResultPin())), Terrain);
    Wire(Mesh->GetCastResultPin(), Pin(Carve, TEXT("StaticMesh")));
    Wire(Empty, Pin(Carve, TEXT("Material")));
    Wire(Out(Transform), Pin(Carve, TEXT("Transform")));
    Pin(Carve, TEXT("CarveFilter"))->DefaultValue = TEXT("ReplaceSolid");
    Pin(Carve, TEXT("Precious"))->DefaultValue = SettleGuest ? TEXT("Ignore") : TEXT("TurnIntoGems");
    Pin(Carve, TEXT("CarverSize"))->DefaultValue = TEXT("CARVE_CELL_SIZE_25");
    return Then(Carve);
}

// Finish the retry pass or revisit the same snapshot once to clear any remaining samples.
void AdvanceStockRound(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Finish = Node<UK2Node_IfThenElse>(Graph);
    Finish->AllocateDefaultPins();
    Wire(Exec, Pin(Finish, TEXT("execute")));
    Wire(FirstStockRound(Graph), Pin(Finish, TEXT("Condition")));
    StoreLiteral(Graph, Pin(Finish, TEXT("else")), TEXT("ChainActive"), TEXT("false"));
    auto* Restart = StoreLiteral(Graph, Then(Finish), TEXT("StockCutRound"), TEXT("1"));
    StoreLiteral(Graph, Restart, TEXT("ChainCursor"), TEXT("0"));
}
