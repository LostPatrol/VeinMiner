// Confirm a guest's first actual removal on the authoritative terrain.
// A stock swing can reach several cells around the last replicated aim.
constexpr TCHAR GuestBreakDistanceSquared[] = TEXT("5625.0");
// Check attached samples in the neighborhood of the original stock swing.
constexpr TCHAR GuestRemovalDistanceSquared[] = TEXT("5625.0");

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
