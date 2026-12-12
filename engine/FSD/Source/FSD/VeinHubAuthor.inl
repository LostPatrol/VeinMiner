// Builds the optional Mod Hub page, registrar and local discovery graphs.

// Only the registrar and page depend on the Mod Hub interfaces.
constexpr TCHAR HubPagePath[] = TEXT("/Game/VeinMiner/WBP_VeinMinerSettings");
constexpr TCHAR HubRegistrarPath[] = TEXT("/Game/VeinMiner/BP_VeinMinerHub");
constexpr TCHAR RigInitPath[] = TEXT("/Game/VeinMiner/InitSpacerig");
constexpr TCHAR HubRuntimeClass[] = TEXT("/Game/ModHub/Mod_ModHub.Mod_ModHub_C");
constexpr TCHAR VeinRegistrarClass[] = TEXT("/Game/VeinMiner/BP_VeinMinerHub.BP_VeinMinerHub_C");
// Discovery runs only until the local Hub has started.
constexpr TCHAR HubClassField[] = TEXT("OptionalHubClass");
constexpr TCHAR HubPollEvent[] = TEXT("FindVeinMinerHub");
constexpr TCHAR HubPollInterval[] = TEXT("1.0");
// Named widget members accessed by the page's generated graph.
constexpr TCHAR KeyControl[] = TEXT("KeyControl");
constexpr TCHAR ToggleControl[] = TEXT("ToggleControl");
constexpr TCHAR CapControl[] = TEXT("CapControl");
constexpr TCHAR ApplyControl[] = TEXT("ApplyControl");
constexpr TCHAR StatusLabel[] = TEXT("StatusLabel");

// Read the public editor interface matching the paths used by Mod Hub.
UClass* VeinHubInterface(const TCHAR* Name)
{
    const auto Path = FString::Printf(TEXT("/Game/_ModHub/%s.%s_C"), Name, Name);
    auto* Class = LoadClass<UInterface>(nullptr, *Path);
    checkf(Class, TEXT("Missing Mod Hub interface %s"), *Path);
    return Class;
}

// Find a page or registrar function's result pins.
UK2Node_FunctionResult* VeinHubResult(UBlueprint* BP, const TCHAR* Name)
{
    for (const auto& Interface : BP->ImplementedInterfaces)
        for (auto* Graph : Interface.Graphs)
            if (Graph->GetFName() == FName(Name))
            {
                TArray<UK2Node_FunctionResult*> Results;
                Graph->GetNodesOfClass(Results);
                if (Results.Num()) return Results[0];
            }
    UE_LOG(LogTemp, Fatal, TEXT("Missing Mod Hub result %s"), Name);
    return nullptr;
}

// Set a Blueprint text pin through the schema.
void VeinText(UEdGraphNode* Node, const TCHAR* Name, const TCHAR* Text)
{
    GetDefault<K2>()->TrySetDefaultText(*Pin(Node, Name), FText::FromString(Text));
}

// Add a compact label that can be localized when the page opens.
UTextBlock* VeinLabel(UWidgetTree* Tree, const TCHAR* Name, const TCHAR* Text, int32 FontSize = 16)
{
    auto* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
    Label->bIsVariable = true;
    Label->SetText(FText::FromString(Text));
    auto Font = Label->Font;
    Font.Size = FontSize;
    Label->SetFont(Font);
    return Label;
}

// Match the amber mode badge and keep secondary text legible on the dark panel.
const FLinearColor HubAmber(1.f, 0.61f, 0.09f);
const FLinearColor HubMuted(0.56f, 0.64f, 0.68f); // Hint text on graphite.
// Align the right column across both groups and the action row.
constexpr float HubFieldWidth = 156.f;

// Pair a localized section heading with a rule that adapts to the available width.
void AddSettingsHeading(UWidgetTree* Tree, UVerticalBox* Form, const TCHAR* Name, const TCHAR* Caption)
{
    auto* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    auto* Title = VeinLabel(Tree, Name, Caption, 13);
    Title->SetColorAndOpacity(FSlateColor(HubAmber));
    Row->AddChildToHorizontalBox(Title)->SetPadding(FMargin(0, 0, 12, 0));
    auto* Rule = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
    Rule->SetPadding(FMargin(0, 1));
    Rule->SetBrushColor(FLinearColor(0.12f, 0.16f, 0.18f));
    auto* Slot = Row->AddChildToHorizontalBox(Rule);
    Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Slot->SetVerticalAlignment(VAlign_Center);
    Form->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 8, 0, 5));
}

// Leave the label column flexible so hints wrap without pushing controls out of view.
void AddSettingsRow(UWidgetTree* Tree, UVerticalBox* Form, const TCHAR* Name, const TCHAR* Caption,
    UWidget* Control, UTextBlock* Hint = nullptr)
{
    auto* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    auto* Text = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    auto* Label = VeinLabel(Tree, Name, Caption, 15);
    Label->SetAutoWrapText(true);
    Text->AddChildToVerticalBox(Label);
    if (Hint)
    {
        Hint->SetColorAndOpacity(FSlateColor(HubMuted));
        Hint->SetAutoWrapText(true);
        Text->AddChildToVerticalBox(Hint)->SetPadding(FMargin(0, 3, 0, 0));
    }
    auto* Left = Row->AddChildToHorizontalBox(Text);
    Left->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Left->SetVerticalAlignment(VAlign_Center);
    Left->SetPadding(FMargin(0, 0, 14, 0));
    auto* Field = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    Field->SetWidthOverride(HubFieldWidth);
    Field->SetMinDesiredHeight(36.f);
    Field->AddChild(Control);
    Row->AddChildToHorizontalBox(Field)->SetVerticalAlignment(VAlign_Center);
    Form->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 7));
}

// Author native UMG controls so keyboard and pointer input use Slate focus.
void BuildVeinSettingsForm(UWidgetBlueprint* BP)
{
    auto* Tree = BP->WidgetTree;
    auto* Scroll = Tree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("SettingsScroll"));
    auto* Panel = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsPanel"));
    auto* Form = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsForm"));
    Tree->RootWidget = Scroll;
    Scroll->AddChild(Panel);
    Panel->SetPadding(FMargin(24, 12, 24, 22));
    Panel->SetBrushColor(FLinearColor(0.016f, 0.026f, 0.035f, 0.96f));
    Panel->AddChild(Form);

    AddSettingsHeading(Tree, Form, TEXT("ControlsHeading"), TEXT("CONTROLS"));
    auto* Key = Tree->ConstructWidget<UInputKeySelector>(UInputKeySelector::StaticClass(), KeyControl);
    Key->bIsVariable = true;
    Key->SetAllowModifierKeys(false);
    Key->SetAllowGamepadKeys(true);
    Key->SetEscapeKeys({EKeys::Escape});
    Key->TextStyle.Font.Size = 14;
    Key->TextStyle.ColorAndOpacity = FSlateColor(FLinearColor::White);
    // Flat brushes use only Slate's built-in white texture on every client.
    const FSlateColorBrush Field(FLinearColor(0.064f, 0.094f, 0.12f));
    const FSlateColorBrush Hover(FLinearColor(0.12f, 0.18f, 0.22f));
    Key->WidgetStyle.SetNormal(Field).SetHovered(Hover).SetPressed(Hover);
    AddSettingsRow(Tree, Form, TEXT("KeyLabel"), TEXT("Activation key"), Key);

    auto* Toggle = Tree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), ToggleControl);
    Toggle->bIsVariable = true;
    // Show the state in text, independent of the platform's checkbox texture.
    const FSlateColorBrush Active(FLinearColor(0.22f, 0.13f, 0.028f));
    const FSlateColorBrush ActiveHover(FLinearColor(0.32f, 0.18f, 0.034f));
    Toggle->WidgetStyle.SetCheckBoxType(ESlateCheckBoxType::ToggleButton)
        .SetPadding(FMargin(0, 7)).SetBorderBackgroundColor(FSlateColor(FLinearColor::White))
        .SetUncheckedImage(Field).SetUncheckedHoveredImage(Hover).SetUncheckedPressedImage(Active)
        .SetCheckedImage(Active).SetCheckedHoveredImage(ActiveHover).SetCheckedPressedImage(Field);
    auto* State = VeinLabel(Tree, TEXT("ToggleState"), TEXT("Off"), 14);
    State->SetJustification(ETextJustify::Center);
    Toggle->AddChild(State);
    auto* Hint = VeinLabel(Tree, TEXT("ToggleHint"), TEXT("Hold the key when off. Tap to toggle when on."), 12);
    AddSettingsRow(Tree, Form, TEXT("ToggleLabel"), TEXT("Toggle mode"), Toggle, Hint);

    AddSettingsHeading(Tree, Form, TEXT("HostHeading"), TEXT("HOST SETTINGS"));
    auto* Cap = Tree->ConstructWidget<USpinBox>(USpinBox::StaticClass(), CapControl);
    Cap->bIsVariable = true;
    Cap->SetMinValue(1.f);
    Cap->SetMaxValue(FCString::Atof(UpperMemberLimit));
    Cap->SetMinSliderValue(1.f);
    Cap->SetMaxSliderValue(FCString::Atof(UpperMemberLimit));
    Cap->SetDelta(1.f);
    Cap->SetMinFractionalDigits(0);
    Cap->SetMaxFractionalDigits(0);
    Cap->SetAlwaysUsesDeltaSnap(true);
    Cap->Font.Size = 14;
    Cap->Justification = ETextJustify::Center;
    Cap->SetForegroundColor(FSlateColor(FLinearColor::White));
    Cap->WidgetStyle.SetBackgroundBrush(Field).SetHoveredBackgroundBrush(Hover)
        .SetInactiveFillBrush(Active).SetActiveFillBrush(ActiveHover).SetArrowsImage(FSlateNoResource());
    auto* Limit = VeinLabel(Tree, TEXT("CapHint"), TEXT("1–1024 sample points per chain for all players."), 12);
    AddSettingsRow(Tree, Form, TEXT("CapLabel"), TEXT("Max chain cells"), Cap, Limit);

    auto* Apply = Tree->ConstructWidget<UButton>(UButton::StaticClass(), ApplyControl);
    Apply->bIsVariable = true;
    Apply->WidgetStyle.SetNormal(FSlateColorBrush(HubAmber))
        .SetHovered(FSlateColorBrush(FLinearColor(1.f, 0.77f, 0.25f)))
        .SetPressed(FSlateColorBrush(FLinearColor(0.82f, 0.39f, 0.04f)));
    auto* Action = VeinLabel(Tree, TEXT("ApplyLabel"), TEXT("Apply"), 15);
    Action->SetColorAndOpacity(FSlateColor(FLinearColor(0.018f, 0.023f, 0.025f)));
    Apply->AddChild(Action);
    auto* Button = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    Button->SetWidthOverride(HubFieldWidth);
    Button->SetHeightOverride(38.f);
    Button->AddChild(Apply);
    auto* Footer = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    auto* Status = VeinLabel(Tree, StatusLabel, TEXT(""), 13);
    Status->SetAutoWrapText(true);
    auto* Feedback = Footer->AddChildToHorizontalBox(Status);
    Feedback->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Feedback->SetPadding(FMargin(0, 0, 12, 0));
    Feedback->SetVerticalAlignment(VAlign_Center);
    Footer->AddChildToHorizontalBox(Button)->SetVerticalAlignment(VAlign_Center);
    Form->AddChildToVerticalBox(Footer)->SetPadding(FMargin(0, 15, 0, 0));
}

// Use the game language for labels and for the key selector's capture prompt.
UEdGraphPin* VeinLocalizedText(UEdGraph* Graph, const TCHAR* English, const TCHAR* Chinese)
{
    auto* Language = Out(Call(Graph, UKismetInternationalizationLibrary::StaticClass(), TEXT("GetCurrentLanguage")));
    auto* Prefix = Call(Graph, Strings::StaticClass(), TEXT("StartsWith"));
    Wire(Language, Pin(Prefix, TEXT("SourceString")));
    Pin(Prefix, TEXT("InPrefix"))->DefaultValue = TEXT("zh");
    auto* Choose = Call(Graph, Math::StaticClass(), TEXT("SelectString"));
    Pin(Choose, TEXT("A"))->DefaultValue = Chinese;
    Pin(Choose, TEXT("B"))->DefaultValue = English;
    Wire(Out(Prefix), Pin(Choose, TEXT("bPickA")));
    auto* Text = Call(Graph, UKismetTextLibrary::StaticClass(), TEXT("Conv_StringToText"));
    Wire(Out(Choose), Pin(Text, TEXT("InString")));
    return Out(Text);
}

// Set a localized label on the settings page.
UEdGraphPin* SetVeinLabel(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Widget, const TCHAR* English, const TCHAR* Chinese)
{
    auto* Set = Call(Graph, UTextBlock::StaticClass(), TEXT("SetText"), Exec, Read(Graph, Widget));
    Wire(VeinLocalizedText(Graph, English, Chinese), Pin(Set, TEXT("InText")));
    return Then(Set);
}

// Programmatic restores do not fire OnCheckStateChanged, so refresh both paths.
void ShowToggleState(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Checked)
{
    auto* State = VeinBranch(Graph, Exec, Checked);
    SetVeinLabel(Graph, Then(State), TEXT("ToggleState"), TEXT("On"), TEXT("开"));
    SetVeinLabel(Graph, Pin(State, TEXT("else")), TEXT("ToggleState"), TEXT("Off"), TEXT("关"));
}

// Convert the one selected key to the Slate widget's chord format.
void ShowVeinSettings(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Key, UEdGraphPin* Mode, UEdGraphPin* Cap)
{
    auto* Chord = Node<UK2Node_MakeStruct>(Graph);
    Chord->StructType = FInputChord::StaticStruct();
    Chord->AllocateDefaultPins();
    Wire(Key, Pin(Chord, TEXT("Key")));
    auto* SetKey = Call(Graph, UInputKeySelector::StaticClass(), TEXT("SetSelectedKey"), Exec, Read(Graph, KeyControl));
    Wire(Pin(Chord, TEXT("InputChord")), Pin(SetKey, TEXT("InSelectedKey")));
    auto* SetMode = Call(Graph, UCheckBox::StaticClass(), TEXT("SetIsChecked"), Then(SetKey), Read(Graph, ToggleControl));
    Wire(Mode, Pin(SetMode, TEXT("InIsChecked")));
    auto* SetCap = Call(Graph, USpinBox::StaticClass(), TEXT("SetValue"), Then(SetMode), Read(Graph, CapControl));
    Wire(Cap, Pin(SetCap, TEXT("NewValue")));
    ShowToggleState(Graph, Then(SetCap), Mode);
}

// Load saved values or display the current class defaults, including legacy Engine.ini.
void RefreshVeinPage(UEdGraph* Graph, UEdGraphPin* Exec, UClass* CaveClass, UClass* SaveClass)
{
    auto* Prompt = Call(Graph, UInputKeySelector::StaticClass(), TEXT("SetKeySelectionText"), Exec, Read(Graph, KeyControl));
    Wire(VeinLocalizedText(Graph, TEXT("Press a key"), TEXT("请按键")), Pin(Prompt, TEXT("InKeySelectionText")));
    Exec = SetVeinLabel(Graph, Then(Prompt), TEXT("ControlsHeading"), TEXT("CONTROLS"), TEXT("个人操作"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("KeyLabel"), TEXT("Activation key"), TEXT("激活键"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ToggleLabel"), TEXT("Toggle mode"), TEXT("切换模式"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ToggleHint"), TEXT("Hold the key when off. Tap to toggle when on."),
        TEXT("关闭时按住生效，开启后按一下切换。"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("HostHeading"), TEXT("HOST SETTINGS"), TEXT("房主设置"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("CapLabel"), TEXT("Max chain cells"), TEXT("单次连锁上限"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("CapHint"), TEXT("1–1024 sample points per chain for all players."),
        TEXT("每次连锁可采样 1–1024 个点，对全队生效。"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ApplyLabel"), TEXT("Apply"), TEXT("应用"));
    Exec = SetVeinLabel(Graph, Exec, StatusLabel, TEXT(""), TEXT(""));
    auto* Host = Out(Call(Graph, System::StaticClass(), TEXT("IsServer")));
    auto* Enable = Call(Graph, UWidget::StaticClass(), TEXT("SetIsEnabled"), Exec, Read(Graph, CapControl));
    Wire(Host, Pin(Enable, TEXT("bInIsEnabled")));
    UEdGraphPin* Next = nullptr;
    auto* Saved = LoadVeinSettings(Graph, Then(Enable), SaveClass, Next);
    auto* HasSave = VeinBranch(Graph, Next, Valid(Graph, Saved));
    ShowVeinSettings(Graph, Then(HasSave), Read(Graph, SettingsFields[0], SaveClass, Saved),
        Read(Graph, SettingsFields[1], SaveClass, Saved), Read(Graph, SettingsFields[2], SaveClass, Saved));
    auto* Defaults = Node<UK2Node_GetClassDefaults>(Graph);
    Defaults->AllocateDefaultPins();
    auto* ClassPin = Pin(Defaults, TEXT("Class"));
    ClassPin->DefaultObject = CaveClass;
    Defaults->PinDefaultValueChanged(ClassPin);
    ShowVeinSettings(Graph, Pin(HasSave, TEXT("else")), Pin(Defaults, SettingsFields[0]),
        Pin(Defaults, SettingsFields[1]), Pin(Defaults, SettingsFields[2]));
}

// Check a digital input key and keep the mining button available.
UEdGraphPin* IsVeinActivationKey(UEdGraph* Graph, UEdGraphPin* Key)
{
    auto* IsValid = Call(Graph, UKismetInputLibrary::StaticClass(), TEXT("Key_IsValid"));
    Wire(Key, Pin(IsValid, TEXT("Key")));
    auto* IsAnalog = Call(Graph, UKismetInputLibrary::StaticClass(), TEXT("Key_IsAnalog"));
    Wire(Key, Pin(IsAnalog, TEXT("Key")));
    auto* IsMining = Call(Graph, UKismetInputLibrary::StaticClass(), TEXT("EqualEqual_KeyKey"));
    Wire(Key, Pin(IsMining, TEXT("A")));
    Pin(IsMining, TEXT("B"))->DefaultValue = TEXT("LeftMouseButton");
    auto* Blocked = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(IsAnalog), Pin(Blocked, TEXT("A")));
    Wire(Out(IsMining), Pin(Blocked, TEXT("B")));
    auto* Allowed = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Out(Blocked), Pin(Allowed, TEXT("A")));
    auto* Both = Call(Graph, Math::StaticClass(), TEXT("BooleanAND"));
    Wire(Out(IsValid), Pin(Both, TEXT("A")));
    Wire(Out(Allowed), Pin(Both, TEXT("B")));
    return Out(Both);
}

// Save a complete set of values before changing the live cave instance.
void ApplyVeinPage(UEdGraph* Graph, UEdGraphPin* Exec, UClass* CaveClass, UClass* SaveClass)
{
    auto* Chord = Read(Graph, TEXT("SelectedKey"), UInputKeySelector::StaticClass(), Read(Graph, KeyControl));
    auto* Key = Pin(Break(Graph, FInputChord::StaticStruct(), Chord), TEXT("Key"));
    auto* Allowed = VeinBranch(Graph, Exec, IsVeinActivationKey(Graph, Key));
    SetVeinLabel(Graph, Pin(Allowed, TEXT("else")), StatusLabel,
        TEXT("Pick a key other than Left Mouse Button."), TEXT("请选择鼠标左键以外的按键。"));
    auto* Mode = Out(Call(Graph, UCheckBox::StaticClass(), TEXT("IsChecked"), nullptr, Read(Graph, ToggleControl)));
    auto* Round = Call(Graph, Math::StaticClass(), TEXT("Round"));
    Wire(Out(Call(Graph, USpinBox::StaticClass(), TEXT("GetValue"), nullptr, Read(Graph, CapControl))), Pin(Round, TEXT("A")));
    auto* Cap = Call(Graph, Math::StaticClass(), TEXT("Clamp"));
    Wire(Out(Round), Pin(Cap, TEXT("Value")));
    Pin(Cap, TEXT("Min"))->DefaultValue = TEXT("1");
    Pin(Cap, TEXT("Max"))->DefaultValue = UpperMemberLimit;
    auto* New = Call(Graph, Game::StaticClass(), TEXT("CreateSaveGameObject"), Then(Allowed));
    Pin(New, TEXT("SaveGameClass"))->DefaultObject = SaveClass;
    auto* Saved = CoopCast(Graph, Out(New), SaveClass);
    auto* Available = VeinBranch(Graph, Then(New), Valid(Graph, Saved));
    SetVeinLabel(Graph, Pin(Available, TEXT("else")), StatusLabel, TEXT("Could not save settings."), TEXT("无法保存设置。"));
    auto* Write = WriteSetting(Graph, Then(Available), SaveClass, Saved, SettingsFields[0], Key);
    Write = WriteSetting(Graph, Write, SaveClass, Saved, SettingsFields[1], Mode);
    Write = WriteSetting(Graph, Write, SaveClass, Saved, SettingsFields[2], Out(Cap));
    auto* SaveToSlot = Call(Graph, Game::StaticClass(), TEXT("SaveGameToSlot"), Write);
    Pin(SaveToSlot, TEXT("SlotName"))->DefaultValue = VeinSettingsSlot;
    Wire(Saved, Pin(SaveToSlot, TEXT("SaveGameObject")));
    auto* Success = VeinBranch(Graph, Then(SaveToSlot), Out(SaveToSlot));
    SetVeinLabel(Graph, Pin(Success, TEXT("else")), StatusLabel, TEXT("Could not save settings."), TEXT("无法保存设置。"));
    auto* Done = SetVeinLabel(Graph, Then(Success), StatusLabel, TEXT("Saved"), TEXT("已保存"));
    auto* Find = Call(Graph, Game::StaticClass(), TEXT("GetActorOfClass"), Done);
    Pin(Find, TEXT("ActorClass"))->DefaultObject = CaveClass;
    auto* Cave = CoopCast(Graph, Out(Find), CaveClass);
    Call(Graph, CaveClass, ReloadSettingsEvent, When(Graph, Then(Find), Valid(Graph, Cave)), Cave);
}

// Build an event override from the widget class or Mod Hub page interface.
UEdGraphPin* VeinPageEvent(UEdGraph* Graph, UClass* Class, const TCHAR* Name)
{
    auto* Entry = Node<UK2Node_Event>(Graph);
    Entry->EventReference.SetExternalMember(FName(Name), Class);
    Entry->bOverrideFunction = true;
    Entry->AllocateDefaultPins();
    return Then(Entry);
}

// Compile the UMG tree before binding Apply to the generated button property.
UClass* GenerateVeinPage(UClass* CaveClass, UClass* SaveClass)
{
    auto* BP = CastChecked<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UUserWidget::StaticClass(),
        CreatePackage(HubPagePath), FName(*FPackageName::GetLongPackageAssetName(HubPagePath)), BPTYPE_Normal,
        UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
    auto* Interface = VeinHubInterface(TEXT("IHubPageWidget"));
    check(FBlueprintEditorUtils::ImplementNewInterface(BP, Interface->GetFName()));
    VeinText(VeinHubResult(BP, TEXT("GetPageInfo")), TEXT("PageName"), TEXT("Settings"));
    Pin(VeinHubResult(BP, TEXT("GetContainerMode")), TEXT("bStretchToContainer"))->DefaultValue = TEXT("true");
    BuildVeinSettingsForm(BP);
    FKismetEditorUtilities::CompileBlueprint(BP);
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    RefreshVeinPage(Graph, VeinPageEvent(Graph, UUserWidget::StaticClass(), TEXT("Construct")), CaveClass, SaveClass);
    RefreshVeinPage(Graph, VeinPageEvent(Graph, Interface, TEXT("HubPageOpened")), CaveClass, SaveClass);
    auto* Toggle = Node<UK2Node_ComponentBoundEvent>(Graph);
    Toggle->InitializeComponentBoundEventParams(FindFProperty<FObjectProperty>(BP->GeneratedClass, ToggleControl),
        FindFProperty<FMulticastDelegateProperty>(UCheckBox::StaticClass(), TEXT("OnCheckStateChanged")));
    Toggle->AllocateDefaultPins();
    ShowToggleState(Graph, Then(Toggle), Pin(Toggle, TEXT("bIsChecked")));
    auto* Apply = Node<UK2Node_ComponentBoundEvent>(Graph);
    Apply->InitializeComponentBoundEventParams(FindFProperty<FObjectProperty>(BP->GeneratedClass, ApplyControl),
        FindFProperty<FMulticastDelegateProperty>(UButton::StaticClass(), TEXT("OnClicked")));
    Apply->AllocateDefaultPins();
    ApplyVeinPage(Graph, Then(Apply), CaveClass, SaveClass);
    Save(BP);
    return BP->GeneratedClass;
}

// Register the settings page only in a world running Mod Hub.
void GenerateVeinRegistrar(UClass* PageClass)
{
    auto* BP = Create(HubRegistrarPath, AActor::StaticClass());
    auto* Interface = VeinHubInterface(TEXT("IHubMod"));
    constexpr TCHAR PageField[] = TEXT("SettingsPage"); // Retain one page instance in this world.
    check(FBlueprintEditorUtils::AddMemberVariable(BP, PageField, MemberType(K2::PC_Object, PageClass)));
    check(FBlueprintEditorUtils::ImplementNewInterface(BP, Interface->GetFName()));
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    auto* Info = VeinHubResult(BP, TEXT("GetModInfo"));
    VeinText(Info, TEXT("ModName"), TEXT("Vein Miner"));
    VeinText(Info, TEXT("ModAuthor"), TEXT("LostPatrol"));
    auto* Pages = VeinHubResult(BP, TEXT("GetModPages"));
    auto* Graph = Pages->GetGraph();
    TArray<UK2Node_FunctionEntry*> Entries;
    Graph->GetNodesOfClass(Entries);
    check(Entries.Num() == 1);
    auto* Enter = Then(Entries[0]);
    Enter->BreakAllPinLinks();
    auto* Cached = Read(Graph, PageField);
    auto* Existing = VeinBranch(Graph, Enter, Valid(Graph, Cached));
    Wire(Then(Existing), Pin(Pages, TEXT("execute")));
    auto* Make = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Pin(Existing, TEXT("else")));
    Pin(Make, TEXT("WidgetType"))->DefaultObject = PageClass;
    Wire(Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerController"))), Pin(Make, TEXT("OwningPlayer")));
    Wire(Store(Graph, Then(Make), PageField, CoopCast(Graph, Out(Make), PageClass)), Pin(Pages, TEXT("execute")));
    auto* Array = Node<UK2Node_MakeArray>(Graph);
    Array->AllocateDefaultPins();
    Wire(Pin(Array, TEXT("Array")), Pin(Pages, TEXT("HubPages")));
    Wire(Cached, Pin(Array, TEXT("[0]")));
    Save(BP);
}

// A runtime string path keeps the cave and rig assets loadable without Mod Hub.
UEdGraphPin* LoadVeinActorClass(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Path, UEdGraphPin*& Next)
{
    auto* SoftPath = Call(Graph, System::StaticClass(), TEXT("MakeSoftClassPath"));
    Pin(SoftPath, TEXT("PathString"))->DefaultValue = Path;
    auto* Reference = Call(Graph, System::StaticClass(), TEXT("Conv_SoftClassPathToSoftClassRef"));
    Wire(Out(SoftPath), Pin(Reference, TEXT("SoftClassPath")));
    auto* Load = Call(Graph, System::StaticClass(), TEXT("LoadClassAsset_Blocking"), Exec);
    Wire(Out(Reference), Pin(Load, TEXT("AssetClass")));
    auto* Actor = Node<UK2Node_ClassDynamicCast>(Graph);
    Actor->TargetType = AActor::StaticClass();
    Actor->SetPurity(true);
    Actor->AllocateDefaultPins();
    Wire(Out(Load), Actor->GetCastSourcePin());
    Next = Then(Load);
    return Actor->GetCastResultPin();
}

// Set an actor timer using a stock Blueprint timer by function name.
UEdGraphPin* VeinTimer(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Target,
    const TCHAR* Name, const TCHAR* Seconds, bool Loop = false)
{
    auto* Timer = Call(Graph, System::StaticClass(), TEXT("K2_SetTimer"), Exec);
    if (Target) Wire(Target, Pin(Timer, TEXT("Object")));
    Pin(Timer, TEXT("FunctionName"))->DefaultValue = Name;
    Pin(Timer, TEXT("Time"))->DefaultValue = Seconds;
    Pin(Timer, TEXT("bLooping"))->DefaultValue = Loop ? TEXT("true") : TEXT("false");
    return Then(Timer);
}

// Store the optional class until Mod Hub's initializer has spawned its actor.
void AddHubMember(UBlueprint* BP)
{
    check(FBlueprintEditorUtils::AddMemberVariable(BP, HubClassField, MemberType(K2::PC_Class, AActor::StaticClass())));
}

// Discover the local Hub, register once, then refresh the Hub's visible pages.
void StartHubDiscovery(UEdGraph* Graph, UEdGraphPin* Begin)
{
    UEdGraphPin* Next = nullptr;
    auto* HubClass = LoadVeinActorClass(Graph, Begin, HubRuntimeClass, Next);
    auto* ClassValid = Call(Graph, System::StaticClass(), TEXT("IsValidClass"));
    Wire(HubClass, Pin(ClassValid, TEXT("Class")));
    auto* Stored = Store(Graph, When(Graph, Next, Out(ClassValid)), HubClassField, HubClass);
    VeinTimer(Graph, Stored, nullptr, HubPollEvent, HubPollInterval, true);

    auto* Poll = VeinCustomEvent(Graph, HubPollEvent);
    auto* FindHub = Call(Graph, Game::StaticClass(), TEXT("GetActorOfClass"), Then(Poll));
    Wire(Read(Graph, HubClassField), Pin(FindHub, TEXT("ActorClass")));
    auto* Hub = Out(FindHub);
    auto* Player = Out(Call(Graph, Game::StaticClass(), TEXT("GetPlayerController")));
    auto* Found = When(Graph, When(Graph, Then(FindHub), Valid(Graph, Hub)), Valid(Graph, Player));
    auto* Clear = Call(Graph, System::StaticClass(), TEXT("K2_ClearTimer"), Found);
    Pin(Clear, TEXT("FunctionName"))->DefaultValue = HubPollEvent;
    auto* Registrar = LoadVeinActorClass(Graph, Then(Clear), VeinRegistrarClass, Next);
    auto* Find = Call(Graph, Game::StaticClass(), TEXT("GetActorOfClass"), Next);
    Wire(Registrar, Pin(Find, TEXT("ActorClass")));
    auto* Existing = VeinBranch(Graph, Then(Find), Valid(Graph, Out(Find)));
    auto* Spawn = Call(Graph, Game::StaticClass(), TEXT("BeginDeferredActorSpawnFromClass"), Pin(Existing, TEXT("else")));
    auto* Transform = Out(Call(Graph, Math::StaticClass(), TEXT("MakeTransform")));
    Wire(Registrar, Pin(Spawn, TEXT("ActorClass")));
    Wire(Transform, Pin(Spawn, TEXT("SpawnTransform")));
    Pin(Spawn, TEXT("CollisionHandlingOverride"))->DefaultValue = TEXT("AlwaysSpawn");
    auto* Finish = Call(Graph, Game::StaticClass(), TEXT("FinishSpawningActor"), When(Graph, Then(Spawn), Valid(Graph, Out(Spawn))));
    Wire(Out(Spawn), Pin(Finish, TEXT("Actor")));
    Wire(Transform, Pin(Finish, TEXT("SpawnTransform")));
    auto* Scan = VeinTimer(Graph, Then(Finish), Hub, TEXT("SearchForMods"), TEXT("0.05"));
    VeinTimer(Graph, Scan, Hub, TEXT("RefreshPages"), TEXT("0.15"));
}

// Generate the optional assets and let the rig register the same settings page.
void GenerateHubAssets(UClass* CaveClass, UClass* SaveClass)
{
    GenerateVeinRegistrar(GenerateVeinPage(CaveClass, SaveClass));
    auto* Rig = Create(RigInitPath, AActor::StaticClass());
    AddHubMember(Rig);
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(Rig);
    StartHubDiscovery(Graph, Then(Event(Graph, TEXT("ReceiveBeginPlay"))));
    Save(Rig);
}
