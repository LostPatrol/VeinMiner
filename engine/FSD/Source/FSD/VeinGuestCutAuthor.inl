// Confirm guest breaks and settle both local and remote stock cuts into the miner's bag.

// Stay below the worker's 80 ms tick to avoid skipping every other tick due to jitter.
constexpr TCHAR GuestCutInterval[] = TEXT("0.06");
// A stock swing can reach several cells around the last replicated aim.
constexpr TCHAR GuestBreakDistanceSquared[] = TEXT("5625.0");
// Check attached samples in the neighborhood of the original stock swing.
constexpr TCHAR GuestRemovalDistanceSquared[] = TEXT("5625.0");
// Split at eight units so both the pickup and the retained share hold at least four.
constexpr TCHAR StockDropThreshold[] = TEXT("8.0");
// Share the same half between the spawned pickup and the pending balance.
constexpr TCHAR StockDropShare[] = TEXT("0.5");

// Keep the batch's opening volumes in the same order as the cached material list.
void StockPayoutMembers(UBlueprint* BP)
{
    FEdGraphPinType Number;
    Number.PinCategory = K2::PC_Float;
    Number.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("OpeningVolumes"), Number));
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PendingDrops"), Number));
    FEdGraphPinType Materials;
    Materials.PinCategory = K2::PC_Object;
    Materials.PinSubCategoryObject = UTerrainMaterial::StaticClass();
    Materials.ContainerType = EPinContainerType::Array;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("PayoutMaterials"), Materials));
}

// A stock swing can remove part of the ore around the aim while leaving its seed intact.
UEdGraphPin* CheckGuestRemoval(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Ore)
{
    auto* Reset = StoreLiteral(Graph, Exec, TEXT("GuestRemovalSeen"), TEXT("false"));
    auto* Loop = ForEachMapping(Graph, Reset, Read(Graph, TEXT("ScanMatches")));
    auto* Point = Pin(Loop, TEXT("Array Element"));
    auto* Distance = Call(Graph, Math::StaticClass(), TEXT("Vector_DistanceSquared"));
    Wire(Point, Pin(Distance, TEXT("V1")));
    Wire(Read(Graph, TEXT("ChainHitPos")), Pin(Distance, TEXT("V2")));
    auto* Near = Call(Graph, Math::StaticClass(), TEXT("LessEqual_FloatFloat"));
    Wire(Out(Distance), Pin(Near, TEXT("A")));
    Pin(Near, TEXT("B"))->DefaultValue = GuestRemovalDistanceSquared;
    auto* Missing = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(SampleOre(Graph, Terrain, Point, Ore), Pin(Missing, TEXT("A")));
    auto* Removed = When(Graph, When(Graph, Pin(Loop, TEXT("LoopBody")), Out(Near)), Out(Missing));
    StoreLiteral(Graph, Removed, TEXT("GuestRemovalSeen"), TEXT("true"));
    return Pin(Loop, TEXT("Completed"));
}

// Flush pending edits without requesting an extra tessellation pass.
UEdGraphPin* CommitStockTerrain(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain)
{
    auto* Commit = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("BaseLayerCommit"), Exec, Terrain);
    Pin(Commit, TEXT("blocking"))->DefaultValue = TEXT("true");
    return Then(Commit);
}

// Find the eight supported resource materials once on the worker's first batch.
UEdGraphPin* CachePayoutMaterials(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain,
    const TArray<FVeinMask>& Ores)
{
    auto* Steps = Node<UK2Node_ExecutionSequence>(Graph);
    Steps->AllocateDefaultPins();
    Wire(Exec, Pin(Steps, TEXT("execute")));
    auto* Empty = Call(Graph, Math::StaticClass(), TEXT("EqualEqual_IntInt"));
    Wire(Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("PayoutMaterials"))), Pin(Empty, TEXT("A")));
    auto* Catalog = Read(Graph, TEXT("TerrainMaterials"), ADeepCSGWorld::StaticClass(), Terrain);
    auto* First = When(Graph, Steps->GetThenPinGivenIndex(0), Out(Empty));
    auto* Loop = ForEachMapping(Graph, When(Graph, First, Valid(Graph, Catalog)),
        Read(Graph, TEXT("Materials"), UTerrainMaterialsCollection::StaticClass(), Catalog));
    auto* Item = Pin(Loop, TEXT("Array Element"));
    auto* Check = When(Graph, Pin(Loop, TEXT("LoopBody")), Valid(Graph, Item));
    auto* Match = When(Graph, Check, IsSupportedOre(Graph, Item, Ores));
    auto* Add = VectorArray(Graph, TEXT("Array_AddUnique"), TEXT("PayoutMaterials"), Match);
    Wire(Item, Pin(Add, TEXT("NewItem")));
    // A custom terrain catalog may omit the active vein. Always settle its actual material.
    auto* Target = VectorArray(Graph, TEXT("Array_AddUnique"), TEXT("PayoutMaterials"), Steps->GetThenPinGivenIndex(1));
    Wire(Read(Graph, TEXT("ScanOre")), Pin(Target, TEXT("NewItem")));
    // Material order is append-only, so growing the array preserves earlier fractions.
    auto* Resize = VectorArray(Graph, TEXT("Array_Resize"), TEXT("PendingDrops"), Then(Target));
    Wire(Out(VectorArray(Graph, TEXT("Array_Length"), TEXT("PayoutMaterials"))), Pin(Resize, TEXT("Size")));
    return Then(Resize);
}

// Commit earlier digs first. No other player input runs between these two measurements.
UEdGraphPin* BeginStockBatch(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain,
    const TArray<FVeinMask>& Ores)
{
    auto* Cached = CachePayoutMaterials(Graph, Exec, Terrain, Ores);
    auto* Clear = VectorArray(Graph, TEXT("Array_Clear"), TEXT("OpeningVolumes"), Cached);
    auto* Loop = ForEachMapping(Graph, CommitStockTerrain(Graph, Then(Clear), Terrain), Read(Graph, TEXT("PayoutMaterials")));
    auto* Volume = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("FindTotalVolumeOfMaterialInWorld"),
        Pin(Loop, TEXT("LoopBody")), Terrain);
    Wire(Pin(Loop, TEXT("Array Element")), Pin(Volume, TEXT("Material")));
    auto* Save = VectorArray(Graph, TEXT("Array_Add"), TEXT("OpeningVolumes"), Then(Volume));
    Wire(Out(Volume), Pin(Save, TEXT("NewItem")));
    return Pin(Loop, TEXT("Completed"));
}

// Release a full pickup during a chain, or all remaining ore when the chain ends.
void DropExcess(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Data, UEdGraphPin* Index,
    UEdGraphPin* Remainder = nullptr)
{
    auto* Pending = VectorArray(Graph, TEXT("Array_Get"), TEXT("PendingDrops"));
    Wire(Index, Pin(Pending, TEXT("Index")));
    auto* Amount = Pin(Pending, TEXT("Item"));
    if (Remainder)
    {
        auto* Sum = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
        Wire(Amount, Pin(Sum, TEXT("A")));
        Wire(Remainder, Pin(Sum, TEXT("B")));
        auto* Save = VectorArray(Graph, TEXT("Array_Set"), TEXT("PendingDrops"), Exec);
        Wire(Index, Pin(Save, TEXT("Index")));
        Wire(Out(Sum), Pin(Save, TEXT("Item")));
        Exec = Then(Save);
    }
    auto* Ready = Call(Graph, Math::StaticClass(), Remainder ? TEXT("GreaterEqual_FloatFloat") : TEXT("Greater_FloatFloat"));
    Wire(Amount, Pin(Ready, TEXT("A")));
    if (Remainder) Pin(Ready, TEXT("B"))->DefaultValue = StockDropThreshold;
    // Keep half for the tail, so a final fractional cut never makes a tiny extra pickup.
    auto* Pickup = Amount;
    if (Remainder)
    {
        auto* Half = Call(Graph, Math::StaticClass(), TEXT("Multiply_FloatFloat"));
        Wire(Amount, Pin(Half, TEXT("A")));
        Pin(Half, TEXT("B"))->DefaultValue = StockDropShare;
        Pickup = Out(Half);
    }
    auto* Transform = Call(Graph, Math::StaticClass(), TEXT("MakeTransform"));
    Wire(Read(Graph, TEXT("ChainHitPos")), Pin(Transform, TEXT("Location")));
    auto* Spawn = Call(Graph, ACaveWorm::StaticClass(), TEXT("SpawnResource"), When(Graph, Exec, Out(Ready)));
    Wire(Data, Pin(Spawn, TEXT("Data")));
    Wire(Pickup, Pin(Spawn, TEXT("Size")));
    Wire(Out(Transform), Pin(Spawn, TEXT("Transform")));
    auto* Balance = VectorArray(Graph, TEXT("Array_Set"), TEXT("PendingDrops"), Then(Spawn));
    Wire(Index, Pin(Balance, TEXT("Index")));
    if (Remainder) Wire(Pickup, Pin(Balance, TEXT("Item")));
    else Pin(Balance, TEXT("Item"))->DefaultValue = TEXT("0.0");
}

// Settle fractions even if the final retry pass did not have to cut anything.
void FlushStockDrops(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Loop = ForEachMapping(Graph, Exec, Read(Graph, TEXT("PayoutMaterials")));
    auto* Data = Read(Graph, TEXT("ResourceData"), UTerrainMaterial::StaticClass(), Pin(Loop, TEXT("Array Element")));
    DropExcess(Graph, Pin(Loop, TEXT("LoopBody")), Data, Pin(Loop, TEXT("Array Index")));
}

// Settle every ore touched by this batch, including the narrow fringe of neighboring veins.
UEdGraphPin* FinishStockBatch(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Bag)
{
    auto* Loop = ForEachMapping(Graph, CommitStockTerrain(Graph, Exec, Terrain), Read(Graph, TEXT("PayoutMaterials")));
    auto* Ore = Pin(Loop, TEXT("Array Element"));
    auto* End = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("FindTotalVolumeOfMaterialInWorld"),
        Pin(Loop, TEXT("LoopBody")), Terrain);
    Wire(Ore, Pin(End, TEXT("Material")));
    auto* Start = VectorArray(Graph, TEXT("Array_Get"), TEXT("OpeningVolumes"));
    Wire(Pin(Loop, TEXT("Array Index")), Pin(Start, TEXT("Index")));
    auto* Delta = Call(Graph, Math::StaticClass(), TEXT("Subtract_FloatFloat"));
    Wire(Pin(Start, TEXT("Item")), Pin(Delta, TEXT("A")));
    Wire(Out(End), Pin(Delta, TEXT("B")));
    auto* Mined = Call(Graph, Math::StaticClass(), TEXT("Greater_FloatFloat"));
    Wire(Out(Delta), Pin(Mined, TEXT("A")));
    auto* Data = Read(Graph, TEXT("ResourceData"), UTerrainMaterial::StaticClass(), Ore);
    auto* Entry = Call(Graph, UResourcesComponent::StaticClass(), TEXT("GetResource"),
        When(Graph, Then(End), Out(Mined)), Bag);
    Wire(Data, Pin(Entry, TEXT("Data")));
    Pin(Entry, TEXT("createIfAmountIsZero"))->DefaultValue = TEXT("true");
    auto* ValidRow = Node<UK2Node_IfThenElse>(Graph);
    ValidRow->AllocateDefaultPins();
    Wire(Then(Entry), Pin(ValidRow, TEXT("execute")));
    Wire(Valid(Graph, Out(Entry)), Pin(ValidRow, TEXT("Condition")));
    auto* Index = Pin(Loop, TEXT("Array Index"));
    DropExcess(Graph, Pin(ValidRow, TEXT("else")), Data, Index, Out(Delta));
    auto* Transfer = Call(Graph, UCappedResource::StaticClass(), TEXT("Add"), Then(ValidRow), Out(Entry));
    Wire(Out(Delta), Pin(Transfer, TEXT("amount")));
    auto* Remainder = Call(Graph, Math::StaticClass(), TEXT("Subtract_FloatFloat"));
    Wire(Out(Delta), Pin(Remainder, TEXT("A")));
    Wire(Out(Transfer), Pin(Remainder, TEXT("B")));
    DropExcess(Graph, Then(Transfer), Data, Index, Out(Remainder));
    return Pin(Loop, TEXT("Completed"));
}
