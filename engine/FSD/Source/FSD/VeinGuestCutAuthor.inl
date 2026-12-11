// Confirm guest breaks and settle stock terrain cuts into the initiating player's bag.

// Pace guest terrain edits even when their ore measurement completes immediately.
constexpr TCHAR GuestCutInterval[] = TEXT("0.18");
// Ignore residual noise when a floating-point amount has been paid.
constexpr TCHAR GuestCreditEpsilon[] = TEXT("0.001");
// A stock swing can reach several cells around the last replicated aim.
constexpr TCHAR GuestBreakDistanceSquared[] = TEXT("5625.0");
// Check attached samples in the neighborhood of the original stock swing.
constexpr TCHAR GuestRemovalDistanceSquared[] = TEXT("5625.0");

// Track the guest's original stock hit and credit awaiting backpack space.
void GuestCutMembers(UBlueprint* BP)
{
    FEdGraphPinType Number;
    Number.PinCategory = K2::PC_Float;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("GuestCredit"), Number));
    FEdGraphPinType Vector;
    Vector.PinCategory = K2::PC_Struct;
    Vector.PinSubCategoryObject = TBaseStructure<FVector>::Get();
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("GuestHitPos"), Vector));
    FEdGraphPinType Flag;
    Flag.PinCategory = K2::PC_Boolean;
    check(FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("GuestRemovalSeen"), Flag));
}

// A stock swing can remove part of the ore around the aim while leaving its seed intact.
UEdGraphPin* CheckGuestRemoval(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Ore)
{
    auto* Reset = StoreLiteral(Graph, Exec, TEXT("GuestRemovalSeen"), TEXT("false"));
    auto* Loop = ForEachMapping(Graph, Reset, Read(Graph, TEXT("ScanMatches")));
    auto* Point = Pin(Loop, TEXT("Array Element"));
    auto* Distance = Call(Graph, Math::StaticClass(), TEXT("Vector_DistanceSquared"));
    Wire(Point, Pin(Distance, TEXT("V1")));
    Wire(Read(Graph, TEXT("GuestHitPos")), Pin(Distance, TEXT("V2")));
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
UEdGraphPin* CommitGuestTerrain(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain)
{
    auto* Commit = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("BaseLayerCommit"), Exec, Terrain);
    Pin(Commit, TEXT("blocking"))->DefaultValue = TEXT("true");
    return Then(Commit);
}

// Read the ore quantity through the stock CSG world on the authority.
UK2Node_CallFunction* GuestVolume(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain)
{
    auto* Volume = Call(Graph, ADeepCSGWorld::StaticClass(), TEXT("FindTotalVolumeOfMaterialInWorld"), Exec, Terrain);
    Wire(Read(Graph, TEXT("ScanOre")), Pin(Volume, TEXT("Material")));
    return Volume;
}

// Measure a single cut within one game-thread execution, with preceding edits already committed.
void ApplyGuestCut(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Terrain, UEdGraphPin* Point)
{
    auto* Start = GuestVolume(Graph, CommitGuestTerrain(Graph, Exec, Terrain), Terrain);
    auto* Cut = ApplyStockCut(Graph, Then(Start), Terrain, Point, true);
    auto* End = GuestVolume(Graph, CommitGuestTerrain(Graph, Cut, Terrain), Terrain);
    auto* Delta = Call(Graph, Math::StaticClass(), TEXT("Subtract_FloatFloat"));
    Wire(Out(Start), Pin(Delta, TEXT("A")));
    Wire(Out(End), Pin(Delta, TEXT("B")));
    auto* Positive = Call(Graph, Math::StaticClass(), TEXT("FMax"));
    Wire(Out(Delta), Pin(Positive, TEXT("A")));
    auto* Total = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
    Wire(Read(Graph, TEXT("GuestCredit")), Pin(Total, TEXT("A")));
    Wire(Out(Positive), Pin(Total, TEXT("B")));
    Store(Graph, Then(End), TEXT("GuestCredit"), Out(Total));
}

// Keep unpaid ore on this worker when its owner has filled the stock backpack.
UEdGraphPin* HasGuestCredit(UEdGraph* Graph)
{
    auto* Credit = Call(Graph, Math::StaticClass(), TEXT("Greater_FloatFloat"));
    Wire(Read(Graph, TEXT("GuestCredit")), Pin(Credit, TEXT("A")));
    Pin(Credit, TEXT("B"))->DefaultValue = GuestCreditEpsilon;
    return Out(Credit);
}

// Credit the measured ore to the worker owner's original resource row.
void UpdateGuestReward(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Owner)
{
    auto* Data = Read(Graph, TEXT("ResourceData"), UTerrainMaterial::StaticClass(), Read(Graph, TEXT("ScanOre")));
    auto* Bag = Out(Call(Graph, AFSDPlayerState::StaticClass(), TEXT("GetPlayerResourceComponent"), nullptr, Owner));
    auto* Owed = When(Graph, Exec, HasGuestCredit(Graph));
    auto* Ready = When(Graph, When(Graph, When(Graph, Owed, Valid(Graph, Owner)), Valid(Graph, Data)), Valid(Graph, Bag));
    auto* Entry = Call(Graph, UResourcesComponent::StaticClass(), TEXT("GetResource"), Ready, Bag);
    Wire(Data, Pin(Entry, TEXT("Data")));
    Pin(Entry, TEXT("createIfAmountIsZero"))->DefaultValue = TEXT("true");
    auto* Row = Out(Entry);
    auto* Room = Call(Graph, Math::StaticClass(), TEXT("Less_FloatFloat"));
    Wire(Read(Graph, TEXT("currentAmount"), UCappedResource::StaticClass(), Row), Pin(Room, TEXT("A")));
    Wire(Read(Graph, TEXT("MaxAmount"), UCappedResource::StaticClass(), Row), Pin(Room, TEXT("B")));
    auto* Pay = When(Graph, When(Graph, Then(Entry), Valid(Graph, Row)), Out(Room));
    auto* Transfer = Call(Graph, UCappedResource::StaticClass(), TEXT("Add"), Pay, Row);
    Wire(Read(Graph, TEXT("GuestCredit")), Pin(Transfer, TEXT("amount")));
    auto* Remainder = Call(Graph, Math::StaticClass(), TEXT("Subtract_FloatFloat"));
    Wire(Read(Graph, TEXT("GuestCredit")), Pin(Remainder, TEXT("A")));
    Wire(Out(Transfer), Pin(Remainder, TEXT("B")));
    Store(Graph, Then(Transfer), TEXT("GuestCredit"), Out(Remainder));
}
