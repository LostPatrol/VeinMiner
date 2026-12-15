// Author a local, non-interactive indicator for chain mining.

// The cave owns the indicator even if Mod Hub is absent.
constexpr TCHAR ModeBadgePath[] = TEXT("/Game/VeinMiner/WBP_VeinMode");
// Keep the badge below the crosshair on different viewport sizes.
constexpr float BadgeOffset = 78.f;

// Place a small amber status label below the reticle and keep the entire HUD click-through.
UClass* GenerateModeBadge()
{
    auto* BP = CastChecked<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UUserWidget::StaticClass(),
        CreatePackage(ModeBadgePath), FName(*FPackageName::GetLongPackageAssetName(ModeBadgePath)), BPTYPE_Normal,
        UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
    auto* Tree = BP->WidgetTree;
    auto* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
    Tree->RootWidget = Canvas;
    Canvas->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* Panel = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
    Panel->SetBrushColor(FLinearColor(0.012f, 0.018f, 0.02f, 0.8f));
    Panel->SetPadding(FMargin(9, 3));
    auto* Label = VeinLabel(Tree, TEXT("ActiveMode"), TEXT("VEIN MINER"), 13);
    Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.64f, 0.12f)));
    Panel->AddChild(Label);
    auto* Slot = Canvas->AddChildToCanvas(Panel);
    Slot->SetAnchors(FAnchors(0.5f, 0.5f));
    Slot->SetAlignment(FVector2D(0.5f, 0.f));
    Slot->SetPosition(FVector2D(0.f, BadgeOffset));
    Slot->SetAutoSize(true);
    Save(BP);
    return BP->GeneratedClass;
}

// Remove only the cave's own indicator on deactivation or travel.
void ClearModeBadge(UEdGraph* Graph, UEdGraphPin* Exec)
{
    auto* Badge = Read(Graph, TEXT("ModeBadge"));
    auto* Remove = Call(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), When(Graph, Exec, Valid(Graph, Badge)), Badge);
    StoreLiteral(Graph, Then(Remove), TEXT("ModeBadge"), TEXT(""));
}

// Use the same resolved state as mining, including the time a hold key is down.
void UpdateModeBadge(UEdGraph* Graph, UEdGraphPin* Exec, UClass* BadgeClass)
{
    auto* Visible = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Read(Graph, TEXT("HideModeBadge")), Pin(Visible, TEXT("A")));
    auto* Active = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Out(Visible), Pin(Active, TEXT("A")));
    Wire(Read(Graph, TEXT("ActivationLatched")), Pin(Active, TEXT("B")));
    auto* Mode = VeinBranch(Graph, Exec, Out(Active));
    ClearModeBadge(Graph, Pin(Mode, TEXT("else")));
    auto* Created = VeinBranch(Graph, Then(Mode), Valid(Graph, Read(Graph, TEXT("ModeBadge"))));
    auto* Local = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerController")));
    auto* Make = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"),
        When(Graph, Pin(Created, TEXT("else")), Valid(Graph, Local)));
    Pin(Make, TEXT("WidgetType"))->DefaultObject = BadgeClass;
    Wire(Local, Pin(Make, TEXT("OwningPlayer")));
    auto* SaveBadge = Store(Graph, When(Graph, Then(Make), Valid(Graph, Out(Make))), TEXT("ModeBadge"), Out(Make));
    auto* PassThrough = Call(Graph, UWidget::StaticClass(), TEXT("SetVisibility"), SaveBadge, Out(Make));
    Pin(PassThrough, TEXT("InVisibility"))->DefaultValue = TEXT("HitTestInvisible");
    Call(Graph, UUserWidget::StaticClass(), TEXT("AddToViewport"), Then(PassThrough), Out(Make));
}
