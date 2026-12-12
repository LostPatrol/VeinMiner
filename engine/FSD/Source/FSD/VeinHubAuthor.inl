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

// Align the form labels while leaving room for the key selector and number input.
void AddSettingsRow(UWidgetTree* Tree, UVerticalBox* Root, const TCHAR* LabelName, const TCHAR* Caption, UWidget* Control)
{
    auto* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    auto* CaptionBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    CaptionBox->SetWidthOverride(225.f);
    CaptionBox->AddChild(VeinLabel(Tree, LabelName, Caption));
    Row->AddChildToHorizontalBox(CaptionBox)->SetVerticalAlignment(VAlign_Center);
    Row->AddChildToHorizontalBox(Control)->SetVerticalAlignment(VAlign_Center);
    Root->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 6));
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
    Panel->SetPadding(FMargin(18, 14));
    Panel->SetBrushColor(FLinearColor(0.08f, 0.09f, 0.11f, 0.92f));
    Panel->AddChild(Form);

    auto* Key = Tree->ConstructWidget<UInputKeySelector>(UInputKeySelector::StaticClass(), KeyControl);
    Key->bIsVariable = true;
    Key->SetAllowModifierKeys(false);
    Key->SetAllowGamepadKeys(true);
    Key->SetEscapeKeys({EKeys::Escape});
    Key->SetKeySelectionText(FText::FromString(TEXT("Press a key")));
    AddSettingsRow(Tree, Form, TEXT("KeyLabel"), TEXT("Activation key"), Key);

    auto* Toggle = Tree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), ToggleControl);
    Toggle->bIsVariable = true;
    AddSettingsRow(Tree, Form, TEXT("ToggleLabel"), TEXT("Toggle mode"), Toggle);
    auto* Hint = VeinLabel(Tree, TEXT("ToggleHint"), TEXT("Off: hold the key. On: press to toggle."), 13);
    Form->AddChildToVerticalBox(Hint)->SetPadding(FMargin(0, 0, 0, 6));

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
    auto* CapBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
    CapBox->SetWidthOverride(110.f);
    CapBox->AddChild(Cap);
    AddSettingsRow(Tree, Form, TEXT("CapLabel"), TEXT("Max chain cells (host)"), CapBox);

    auto* Apply = Tree->ConstructWidget<UButton>(UButton::StaticClass(), ApplyControl);
    Apply->bIsVariable = true;
    Apply->AddChild(VeinLabel(Tree, TEXT("ApplyLabel"), TEXT("Apply")));
    auto* Footer = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    Footer->AddChildToHorizontalBox(Apply);
    Footer->AddChildToHorizontalBox(VeinLabel(Tree, StatusLabel, TEXT(""), 14))->SetPadding(FMargin(12, 4, 0, 0));
    Form->AddChildToVerticalBox(Footer)->SetPadding(FMargin(0, 12, 0, 0));
}

// Localize the form according to the current game language.
UEdGraphPin* SetVeinLabel(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Widget, const TCHAR* English, const TCHAR* Chinese)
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
    auto* Set = Call(Graph, UTextBlock::StaticClass(), TEXT("SetText"), Exec, Read(Graph, Widget));
    Wire(Out(Text), Pin(Set, TEXT("InText")));
    return Then(Set);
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
}

// Load saved values or display the current class defaults, including legacy Engine.ini.
void RefreshVeinPage(UEdGraph* Graph, UEdGraphPin* Exec, UClass* CaveClass, UClass* SaveClass)
{
    Exec = SetVeinLabel(Graph, Exec, TEXT("KeyLabel"), TEXT("Activation key"), TEXT("激活键"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ToggleLabel"), TEXT("Toggle mode"), TEXT("切换模式"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ToggleHint"), TEXT("Off: hold the key. On: press to toggle."),
        TEXT("关闭时按住生效，开启时按一下切换。"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("CapLabel"), TEXT("Max chain cells (host)"), TEXT("单次连锁上限（房主）"));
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
