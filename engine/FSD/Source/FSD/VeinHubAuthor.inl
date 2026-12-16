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

// Match the Damage Recap Hub canvas and scale the entire page uniformly.
void BuildVeinSettingsForm(UWidgetBlueprint* BP)
{
    auto* Tree = BP->WidgetTree;
    auto* Scale = Tree->ConstructWidget<UScaleBox>();
    Tree->RootWidget = Scale;
    Scale->SetStretch(EStretch::ScaleToFit);
    auto* Box = Tree->ConstructWidget<USizeBox>();
    Box->SetWidthOverride(1080);
    Box->SetHeightOverride(594);
    auto* Fit = CastChecked<UScaleBoxSlot>(Scale->AddChild(Box));
    Fit->SetHorizontalAlignment(HAlign_Center);
    Fit->SetVerticalAlignment(VAlign_Center);
    auto* Page = Tree->ConstructWidget<UCanvasPanel>();
    Box->SetContent(Page);

    const auto Color = [](int R, int G, int B) { return FLinearColor::FromSRGBColor(FColor(R, G, B)); };
    const auto Dark = Color(25,24,23), Shade = Color(41,39,35), Field = Color(62,58,49);
    const auto Amber = Color(255,198,71), Ink = Color(255,249,235), Soft = Color(205,201,191);
    const auto Selected = Color(177,125,30), Hover = Color(94,81,53), Line = Color(73,67,54);
    float PanelTop = 0;
    auto Place = [&](UWidget* Widget, float X, float Y, float W, float H) {
        auto* Slot = Page->AddChildToCanvas(Widget);
        Slot->SetPosition({X,Y-PanelTop});
        Slot->SetSize({W,H});
        Slot->SetAlignment({0,0});
    };
    auto Paint = [&](float X, float Y, float W, float H, FLinearColor Tint, float Angle = 0.f) {
        auto* Tile = Tree->ConstructWidget<UBorder>();
        Tile->SetBrush(FSlateColorBrush(Tint));
        Tile->SetVisibility(ESlateVisibility::HitTestInvisible);
        Tile->SetRenderTransformAngle(Angle);
        Place(Tile, X,Y,W,H);
        return Tile;
    };
    auto Label = [&](const TCHAR* Id, int X, int Y, int W, int H, int Size, FLinearColor Tint) {
        auto* Text = VeinLabel(Tree, Id, TEXT(""), Size);
        if (Size < 21)
        {
            auto Font = Text->Font;
            Font.TypefaceFontName = TEXT("Regular");
            Text->SetFont(Font);
        }
        Text->SetColorAndOpacity(FSlateColor(Tint));
        Text->SetVisibility(ESlateVisibility::HitTestInvisible);
        Text->SetJustification(ETextJustify::Left);
        auto* Wrap = Tree->ConstructWidget<UBorder>();
        Wrap->SetBrush(FSlateNoResource());
        Wrap->SetPadding(FMargin(0));
        Wrap->SetVerticalAlignment(VAlign_Center);
        Wrap->SetContent(Text);
        Wrap->SetVisibility(ESlateVisibility::HitTestInvisible);
        Place(Wrap, X,Y,W,H);
        return Text;
    };
    auto Button = [&](const TCHAR* Id, const TCHAR* Caption, int X, int Y, int W, int H, FLinearColor Base) {
        auto* Control = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Id);
        Control->bIsVariable = true;
        Control->WidgetStyle.SetNormal(FSlateColorBrush(Base))
            .SetHovered(FSlateColorBrush(Base == Amber ? Color(255,217,117) : Hover))
            .SetPressed(FSlateColorBrush(Selected));
        if (Caption)
        {
            auto* Text = VeinLabel(Tree, Caption, TEXT(""), 16);
            Text->SetColorAndOpacity(FSlateColor(Base == Amber ? Dark : Amber));
            Control->SetContent(Text);
        }
        Place(Control, X,Y,W,H);
    };
    auto Section = [&](const TCHAR* Id, int Y, int End) {
        Paint(25,Y+7,6,22,Amber);
        Label(Id,44,Y,300,36,17,Amber);
        Paint(350,Y+18,End-350,1,Line);
    };
    auto Row = [&](const TCHAR* Id, int Y) {
        Paint(25,Y,580,40,Shade);
        Label(Id,47,Y,540,40,16,Ink);
    };
    auto Option = [&](const TCHAR* Id, const TCHAR* Caption, int X, int Y) {
        auto* Choice = Tree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), Id);
        Choice->bIsVariable = true;
        Choice->WidgetStyle.SetCheckBoxType(ESlateCheckBoxType::ToggleButton)
            .SetPadding(FMargin(0)).SetBorderBackgroundColor(FSlateColor(FLinearColor::White))
            .SetUncheckedImage(FSlateColorBrush(Field)).SetUncheckedHoveredImage(FSlateColorBrush(Hover))
            .SetUncheckedPressedImage(FSlateColorBrush(Selected)).SetCheckedImage(FSlateColorBrush(Selected))
            .SetCheckedHoveredImage(FSlateColorBrush(Color(200,146,39))).SetCheckedPressedImage(FSlateColorBrush(Selected));
        auto* Text = VeinLabel(Tree, Caption, TEXT(""), 16);
        Text->SetJustification(ETextJustify::Center);
        Text->SetColorAndOpacity(FSlateColor(Ink));
        Choice->HorizontalAlignment = HAlign_Fill;
        auto* Center = Tree->ConstructWidget<UBorder>();
        Center->SetBrush(FSlateNoResource());
        Center->SetPadding(FMargin(0));
        Center->SetVerticalAlignment(VAlign_Center);
        Center->SetContent(Text);
        Center->SetVisibility(ESlateVisibility::HitTestInvisible);
        Choice->SetContent(Center);
        Place(Choice,X,Y,222,40);
    };

    // Slanted title plate and a pickaxe in a hexagon, built from stock Slate brushes.
    Paint(0,0,1080,594,Dark);
    Paint(0,0,1080,48,Shade);
    Paint(0,0,1080,2,Amber);
    Paint(0,0,220,48,Amber);
    Paint(175,0,110,48,Amber)->SetRenderShear({-28,0});
    Paint(292,0,9,48,Amber)->SetRenderShear({-28,0});
    Paint(306,0,6,48,Selected)->SetRenderShear({-28,0});
    for (int Angle : {0,60,120}) Paint(26,7,20,34,Dark,Angle);
    Paint(34,15,4,21,Amber,42);
    Paint(28,14,13,3,Amber,12);
    Paint(38,19,12,3,Amber,60);
    Label(TEXT("PageTitle"),69,0,195,48,21,Dark);

    Option(TEXT("GeneralTab"),TEXT("GeneralTitle"),605,4);
    Option(TEXT("MineralsTab"),TEXT("MineralsTitle"),833,4);
    auto* Shell = Page;
    auto* Panels = Tree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("Panels"));
    Panels->bIsVariable = true;
    Place(Panels,0,48,1080,464);
    PanelTop = 48;
    auto Panel = [&]() {
        Page = Tree->ConstructWidget<UCanvasPanel>();
        Panels->AddChild(Page);
    };
    Panel();
    Section(TEXT("ControlsHeading"),59,854);
    Button(TEXT("ResetKey"),TEXT("ResetKeyText"),870,61,185,32,Shade);
    // Return arrow on the key reset action.
    for (int Degrees = -126; Degrees <= 126; Degrees += 18)
    {
        float Radians = FMath::DegreesToRadians(float(Degrees));
        Paint(891 + 8*FMath::Cos(Radians), 75.5f + 8*FMath::Sin(Radians), 3, 4, Amber, Degrees);
    }
    Paint(884,66,2.5f,8,Amber);
    Paint(884,71.5f,8,2.5f,Amber);
    Row(TEXT("KeyLabel"),101);
    auto* Key = Tree->ConstructWidget<UInputKeySelector>(UInputKeySelector::StaticClass(), KeyControl);
    Key->bIsVariable = true;
    Key->SetAllowModifierKeys(false);
    Key->SetAllowGamepadKeys(true);
    Key->SetEscapeKeys({EKeys::Escape});
    Key->TextStyle.Font.Size = 16;
    Key->TextStyle.ColorAndOpacity = FSlateColor(Amber);
    Key->WidgetStyle.SetNormal(FSlateColorBrush(Field)).SetHovered(FSlateColorBrush(Hover))
        .SetPressed(FSlateColorBrush(Selected));
    Place(Key,605,101,450,40);
    Row(TEXT("ToggleLabel"),145);
    Option(TEXT("HoldControl"),TEXT("HoldText"),605,145);
    Option(ToggleControl,TEXT("ToggleText"),833,145);
    Label(TEXT("ToggleHint"),47,188,1008,34,15,Soft);

    Section(TEXT("DisplayHeading"),230,1055);
    Row(TEXT("BadgeLabel"),272);
    Option(TEXT("ShowBadge"),TEXT("ShowText"),605,272);
    Option(TEXT("HideBadge"),TEXT("HideText"),833,272);

    Section(TEXT("HostHeading"),330,1055);
    Row(TEXT("CapLabel"),372);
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
    Cap->Font.Size = 16;
    Cap->Justification = ETextJustify::Center;
    Cap->SetForegroundColor(FSlateColor(Ink));
    Cap->WidgetStyle.SetBackgroundBrush(FSlateColorBrush(Field)).SetHoveredBackgroundBrush(FSlateColorBrush(Hover))
        .SetInactiveFillBrush(FSlateColorBrush(Field)).SetActiveFillBrush(FSlateColorBrush(Hover)).SetArrowsImage(FSlateNoResource());
    Place(Cap,665,372,330,40);
    for (bool More : {false,true})
    {
        int X = More ? 995 : 605;
        Button(More ? TEXT("More") : TEXT("Less"),nullptr,X,372,60,40,Field);
        for (int Sign : {-1,1})
            Paint(X+24,390+Sign*4,13,4,Amber,(More ? -45 : 45)*Sign);
    }
    Row(TEXT("LargeLabel"),416);
    Option(TEXT("StandardControl"),TEXT("StandardText"),605,416);
    Option(TEXT("LargeControl"),TEXT("LargeText"),833,416);
    Label(TEXT("CapHint"),47,460,1008,34,15,Soft);

    Panel();
    Section(TEXT("MineralsHeading"),65,665);
    Button(TEXT("EnableAll"),TEXT("EnableAllText"),681,64,181,38,Field);
    Button(TEXT("DisableAll"),TEXT("DisableAllText"),874,64,181,38,Field);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Minerals); ++Index)
    {
        const auto& M = Minerals[Index];
        const int X = 25 + 347 * (Index % 3), Y = 120 + 111 * (Index / 3);
        // Full-card hit target, with the art and status overlaid as non-interactive widgets.
        auto* Card = Tree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), *M.Widget(TEXT("Allow")));
        Card->bIsVariable = true;
        Card->WidgetStyle.SetCheckBoxType(ESlateCheckBoxType::ToggleButton)
            .SetPadding(FMargin(0)).SetBorderBackgroundColor(FSlateColor(FLinearColor::White))
            .SetUncheckedImage(FSlateColorBrush(Shade)).SetUncheckedHoveredImage(FSlateColorBrush(Field))
            .SetUncheckedPressedImage(FSlateColorBrush(Hover)).SetCheckedImage(FSlateColorBrush(Color(92,70,31)))
            .SetCheckedHoveredImage(FSlateColorBrush(Color(128,93,32))).SetCheckedPressedImage(FSlateColorBrush(Selected));
        Place(Card,X,Y,336,99);
        Paint(X+14,Y+14,71,71,Dark);
        auto* Art = Tree->ConstructWidget<UImage>(UImage::StaticClass(), *M.Widget(TEXT("Icon")));
        Art->bIsVariable = true;
        Art->SetVisibility(ESlateVisibility::HitTestInvisible);
        Place(Art,X+19,Y+19,61,61);
        Label(*M.Widget(TEXT("OreName")),X+102,Y,165,99,18,Ink);
        Paint(X+265,Y+32,56,35,Dark);
        Label(*M.Widget(TEXT("State")),X+265,Y+32,56,35,14,Amber)->SetJustification(ETextJustify::Center);
    }
    Label(TEXT("MineralsHint"),30,452,1020,44,15,Soft);
    Page = Shell;
    PanelTop = 0;
    Paint(25,512,1030,1,Line);
    Label(StatusLabel,47,532,540,40,15,Amber);
    Button(TEXT("ResetAll"),TEXT("ResetText"),605,532,222,40,Field);
    Button(ApplyControl,TEXT("ApplyLabel"),833,532,222,40,Amber);
}

// Use the game language for labels and for the key selector's capture prompt.
UEdGraphPin* VeinLocalizedString(UEdGraph* Graph, const TCHAR* English, const TCHAR* Chinese)
{
    auto* Language = Out(Call(Graph, UKismetInternationalizationLibrary::StaticClass(), TEXT("GetCurrentLanguage")));
    auto* Prefix = Call(Graph, Strings::StaticClass(), TEXT("StartsWith"));
    Wire(Language, Pin(Prefix, TEXT("SourceString")));
    Pin(Prefix, TEXT("InPrefix"))->DefaultValue = TEXT("zh");
    auto* Choose = Call(Graph, Math::StaticClass(), TEXT("SelectString"));
    Pin(Choose, TEXT("A"))->DefaultValue = Chinese;
    Pin(Choose, TEXT("B"))->DefaultValue = English;
    Wire(Out(Prefix), Pin(Choose, TEXT("bPickA")));
    return Out(Choose);
}

UEdGraphPin* VeinLocalizedText(UEdGraph* Graph, const TCHAR* English, const TCHAR* Chinese)
{
    auto* Text = Call(Graph, UKismetTextLibrary::StaticClass(), TEXT("Conv_StringToText"));
    Wire(VeinLocalizedString(Graph, English, Chinese), Pin(Text, TEXT("InString")));
    return Out(Text);
}

// Set a localized label on the settings page.
UEdGraphPin* SetVeinLabel(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Widget, const TCHAR* English, const TCHAR* Chinese)
{
    auto* Set = Call(Graph, UTextBlock::StaticClass(), TEXT("SetText"), Exec, Read(Graph, Widget));
    Wire(VeinLocalizedText(Graph, English, Chinese), Pin(Set, TEXT("InText")));
    return Then(Set);
}

// Both choices remain clickable, but exactly one is selected.
UEdGraphPin* SetVeinPair(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* FirstId, const TCHAR* SecondId, UEdGraphPin* Second)
{
    auto* First = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Second, Pin(First, TEXT("A")));
    auto* Left = Call(Graph, UCheckBox::StaticClass(), TEXT("SetIsChecked"), Exec,
        Read(Graph, FirstId));
    Wire(Out(First), Pin(Left, TEXT("InIsChecked")));
    auto* Right = Call(Graph, UCheckBox::StaticClass(), TEXT("SetIsChecked"), Then(Left),
        Read(Graph, SecondId));
    Wire(Second, Pin(Right, TEXT("InIsChecked")));
    return Then(Right);
}

void ShowModeHint(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Toggle)
{
    auto* State = VeinBranch(Graph, Exec, Toggle);
    SetVeinLabel(Graph, Then(State), TEXT("ToggleHint"),
        TEXT("Tap to arm, then break ore with your pickaxe. Tap again to disarm."),
        TEXT("轻按激活键开启连锁，用矿镐敲碎矿石。再次轻按关闭。"));
    SetVeinLabel(Graph, Pin(State, TEXT("else")), TEXT("ToggleHint"),
        TEXT("Hold the activation key until your pickaxe breaks the ore."),
        TEXT("按住激活键，用矿镐敲碎矿石后再松开。"));
}

UEdGraphPin* SetVeinKey(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Key)
{
    auto* Chord = Node<UK2Node_MakeStruct>(Graph);
    Chord->StructType = FInputChord::StaticStruct();
    Chord->AllocateDefaultPins();
    if (Key) Wire(Key, Pin(Chord, TEXT("Key")));
    else Pin(Chord, TEXT("Key"))->DefaultValue = TEXT("Tilde");
    auto* SetKey = Call(Graph, UInputKeySelector::StaticClass(), TEXT("SetSelectedKey"), Exec, Read(Graph, KeyControl));
    Wire(Pin(Chord, TEXT("InputChord")), Pin(SetKey, TEXT("InSelectedKey")));
    return Then(SetKey);
}

void ShowVeinSettings(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Key, UEdGraphPin* Mode,
    UEdGraphPin* Cap, UEdGraphPin* Hidden, UEdGraphPin* Large)
{
    Exec = SetVeinKey(Graph, Exec, Key);
    Exec = SetVeinPair(Graph, Exec, TEXT("HoldControl"), ToggleControl, Mode);
    Exec = SetVeinPair(Graph, Exec, TEXT("ShowBadge"), TEXT("HideBadge"), Hidden);
    Exec = SetVeinPair(Graph, Exec, TEXT("StandardControl"), TEXT("LargeControl"), Large);
    auto* SetCap = Call(Graph, USpinBox::StaticClass(), TEXT("SetValue"), Exec, Read(Graph, CapControl));
    Wire(Cap, Pin(SetCap, TEXT("NewValue")));
    Exec = SetVeinLabel(Graph, Then(SetCap), StatusLabel, TEXT(""), TEXT(""));
    ShowModeHint(Graph, Exec, Mode);
}

UEdGraphPin* MineralChecked(UEdGraph* Graph, const FVeinMineral& M)
{
    return Out(Call(Graph, UCheckBox::StaticClass(), TEXT("IsChecked"), nullptr, Read(Graph, *M.Widget(TEXT("Allow")))));
}

UEdGraphPin* InvertMineral(UEdGraph* Graph, UEdGraphPin* Value)
{
    auto* Invert = Call(Graph, Math::StaticClass(), TEXT("Not_PreBool"));
    Wire(Value, Pin(Invert, TEXT("A")));
    return Out(Invert);
}

UEdGraphPin* MineralStatus(UEdGraph* Graph, UEdGraphPin* Exec, const FVeinMineral& M)
{
    auto* Status = Call(Graph, Math::StaticClass(), TEXT("SelectString"));
    Wire(VeinLocalizedString(Graph, TEXT("ON"), TEXT("开启")), Pin(Status, TEXT("A")));
    Wire(VeinLocalizedString(Graph, TEXT("OFF"), TEXT("关闭")), Pin(Status, TEXT("B")));
    Wire(MineralChecked(Graph, M), Pin(Status, TEXT("bPickA")));
    auto* Text = Call(Graph, UKismetTextLibrary::StaticClass(), TEXT("Conv_StringToText"));
    Wire(Out(Status), Pin(Text, TEXT("InString")));
    auto* Set = Call(Graph, UTextBlock::StaticClass(), TEXT("SetText"), Exec, Read(Graph, *M.Widget(TEXT("State"))));
    Wire(Out(Text), Pin(Set, TEXT("InText")));
    return Then(Set);
}

UEdGraphPin* ShowMinerals(UEdGraph* Graph, UEdGraphPin* Exec, bool Enable,
    UClass* SaveClass = nullptr, UEdGraphPin* Saved = nullptr)
{
    for (const auto& M : Minerals)
    {
        auto* Set = Call(Graph, UCheckBox::StaticClass(), TEXT("SetIsChecked"), Exec, Read(Graph, *M.Widget(TEXT("Allow"))));
        auto* Checked = Pin(Set, TEXT("InIsChecked"));
        if (Saved) Wire(InvertMineral(Graph, Read(Graph, M.Disabled, SaveClass, Saved)), Checked);
        else Checked->DefaultValue = Enable ? TEXT("true") : TEXT("false");
        Exec = MineralStatus(Graph, Then(Set), M);
    }
    return Exec;
}

// Resolve the game's own textures once per widget construction. No art is cooked into our Pak.
UEdGraphPin* MineralArt(UEdGraph* Graph, UEdGraphPin* Exec)
{
    for (const auto& M : Minerals)
    {
        const FString Asset = FString(TEXT("Icons_Resources_Outline_")) + M.Icon;
        auto* Path = Call(Graph, System::StaticClass(), TEXT("MakeSoftObjectPath"));
        Pin(Path, TEXT("PathString"))->DefaultValue = FString(TEXT("/Game/UI/Art/Icons/Icons_Resources/New_Resource_Icons/")) + Asset + TEXT(".") + Asset;
        auto* Reference = Call(Graph, System::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
        Wire(Out(Path), Pin(Reference, TEXT("SoftObjectPath")));
        auto* Load = Call(Graph, System::StaticClass(), TEXT("LoadAsset_Blocking"), Exec);
        Wire(Out(Reference), Pin(Load, TEXT("Asset")));
        auto* Brush = Call(Graph, UImage::StaticClass(), TEXT("SetBrushFromTexture"), Then(Load), Read(Graph, *M.Widget(TEXT("Icon"))));
        Wire(CoopCast(Graph, Out(Load), UTexture2D::StaticClass()), Pin(Brush, TEXT("Texture")));
        Exec = Then(Brush);
    }
    return Exec;
}

UEdGraphPin* SwitchVeinPanel(UEdGraph* Graph, UEdGraphPin* Exec, bool MineralsVisible)
{
    auto* Choice = Call(Graph, System::StaticClass(), TEXT("MakeLiteralBool"));
    Pin(Choice, TEXT("Value"))->DefaultValue = MineralsVisible ? TEXT("true") : TEXT("false");
    Exec = SetVeinPair(Graph, Exec, TEXT("GeneralTab"), TEXT("MineralsTab"), Out(Choice));
    auto* Select = Call(Graph, UWidgetSwitcher::StaticClass(), TEXT("SetActiveWidgetIndex"), Exec, Read(Graph, TEXT("Panels")));
    Pin(Select, TEXT("Index"))->DefaultValue = MineralsVisible ? TEXT("1") : TEXT("0");
    return Then(Select);
}

// Load saved values or display the current class defaults, including legacy Engine.ini.
void RefreshVeinPage(UEdGraph* Graph, UEdGraphPin* Exec, UClass* CaveClass, UClass* SaveClass)
{
    auto* Prompt = Call(Graph, UInputKeySelector::StaticClass(), TEXT("SetKeySelectionText"), Exec, Read(Graph, KeyControl));
    Wire(VeinLocalizedText(Graph, TEXT("Press a key"), TEXT("请按键")), Pin(Prompt, TEXT("InKeySelectionText")));
    Exec = Then(Prompt);
    Exec = SetVeinLabel(Graph, Exec, TEXT("PageTitle"), TEXT("Vein Miner"), TEXT("连锁采矿"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("GeneralTitle"), TEXT("General"), TEXT("常规设置"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("MineralsTitle"), TEXT("Minerals"), TEXT("连锁矿物"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("MineralsHeading"), TEXT("Chain mining"), TEXT("选择连锁矿物"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("EnableAllText"), TEXT("Enable all"), TEXT("全部开启"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("DisableAllText"), TEXT("Disable all"), TEXT("全部关闭"));
    for (const auto& M : Minerals)
        Exec = SetVeinLabel(Graph, Exec, *M.Widget(TEXT("OreName")), M.English, M.Chinese);
    Exec = SetVeinLabel(Graph, Exec, TEXT("ControlsHeading"), TEXT("Controls"), TEXT("个人操作"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ResetKeyText"), TEXT("Reset key"), TEXT("重置按键"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("KeyLabel"), TEXT("Activation key"), TEXT("激活按键"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ToggleLabel"), TEXT("Activation mode"), TEXT("激活方式"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("HoldText"), TEXT("Hold"), TEXT("按住"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ToggleText"), TEXT("Toggle"), TEXT("切换"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("DisplayHeading"), TEXT("Display"), TEXT("界面显示"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("BadgeLabel"), TEXT("Crosshair indicator"), TEXT("准星激活提示"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ShowText"), TEXT("Show"), TEXT("显示"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("HideText"), TEXT("Hide"), TEXT("隐藏"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("HostHeading"), TEXT("Host settings"), TEXT("房主设置"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("CapLabel"), TEXT("Standard sample limit"), TEXT("普通模式采样上限"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("LargeLabel"), TEXT("Extra-large veins"), TEXT("超大矿脉"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("StandardText"), TEXT("Off"), TEXT("关闭"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("LargeText"), TEXT("On"), TEXT("开启"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ResetText"), TEXT("Restore defaults"), TEXT("恢复默认"));
    Exec = SetVeinLabel(Graph, Exec, TEXT("ApplyLabel"), TEXT("Apply"), TEXT("应用"));
    auto* Host = Out(Call(Graph, System::StaticClass(), TEXT("IsServer")));
    for (const TCHAR* Id : {CapControl, TEXT("Less"), TEXT("More"), TEXT("StandardControl"), TEXT("LargeControl")})
    {
        auto* Enable = Call(Graph, UWidget::StaticClass(), TEXT("SetIsEnabled"), Exec, Read(Graph, Id));
        Wire(Host, Pin(Enable, TEXT("bInIsEnabled")));
        Exec = Then(Enable);
    }
    auto* Parts = Node<UK2Node_ExecutionSequence>(Graph);
    Parts->AllocateDefaultPins();
    Wire(Exec, Pin(Parts, TEXT("execute")));
    auto* Role = VeinBranch(Graph, Parts->GetThenPinGivenIndex(0), Host);
    auto* HostHint = SetVeinLabel(Graph, Then(Role), TEXT("MineralsHint"),
        TEXT("Your choices apply to the team. Melted Gold is the shell left by a Crassus Detonator."),
        TEXT("房主的选择对全队生效。熔化金块指自爆王虫留下的黄金球壳。"));
    auto* GuestHint = SetVeinLabel(Graph, Pin(Role, TEXT("else")), TEXT("MineralsHint"),
        TEXT("The host must also allow the mineral. Melted Gold comes from a Crassus Detonator."),
        TEXT("仅当房主也允许时才能连锁。熔化金块指自爆王虫留下的黄金球壳。"));
    SetVeinLabel(Graph, HostHint, TEXT("CapHint"), TEXT("Off uses 1–2048 samples. On allows 16,384 samples and up to 900 extra strikes in 150 s."),
        TEXT("关闭时采样 1–2048 点。开启后全队每次最多采样 16384 点，150 秒内最多追加 900 镐。"));
    SetVeinLabel(Graph, GuestHint, TEXT("CapHint"), TEXT("Only the host can change the team limit."),
        TEXT("仅房主可修改。当前任务使用房主设置的上限。"));
    UEdGraphPin* Next = nullptr;
    auto* Saved = LoadVeinSettings(Graph, Parts->GetThenPinGivenIndex(1), SaveClass, Next);
    auto* HasSave = VeinBranch(Graph, Next, Valid(Graph, Saved));
    ShowVeinSettings(Graph, ShowMinerals(Graph, Then(HasSave), true, SaveClass, Saved), Read(Graph, SettingsFields[0], SaveClass, Saved),
        Read(Graph, SettingsFields[1], SaveClass, Saved), Read(Graph, SettingsFields[2], SaveClass, Saved),
        Read(Graph, SettingsFields[3], SaveClass, Saved), Read(Graph, SettingsFields[4], SaveClass, Saved));
    auto* Defaults = Node<UK2Node_GetClassDefaults>(Graph);
    Defaults->AllocateDefaultPins();
    auto* ClassPin = Pin(Defaults, TEXT("Class"));
    ClassPin->DefaultObject = CaveClass;
    Defaults->PinDefaultValueChanged(ClassPin);
    ShowVeinSettings(Graph, ShowMinerals(Graph, Pin(HasSave, TEXT("else")), true), Pin(Defaults, SettingsFields[0]),
        Pin(Defaults, SettingsFields[1]), Pin(Defaults, SettingsFields[2]), Pin(Defaults, SettingsFields[3]),
        Pin(Defaults, SettingsFields[4]));
}

// Check a digital input key and keep the fire button available.
UEdGraphPin* IsVeinActivationKey(UEdGraph* Graph, UEdGraphPin* Key)
{
    auto* IsValid = Call(Graph, UKismetInputLibrary::StaticClass(), TEXT("Key_IsValid"));
    Wire(Key, Pin(IsValid, TEXT("Key")));
    auto* IsAnalog = Call(Graph, UKismetInputLibrary::StaticClass(), TEXT("Key_IsAnalog"));
    Wire(Key, Pin(IsAnalog, TEXT("Key")));
    auto* IsFire = Call(Graph, UKismetInputLibrary::StaticClass(), TEXT("EqualEqual_KeyKey"));
    Wire(Key, Pin(IsFire, TEXT("A")));
    Pin(IsFire, TEXT("B"))->DefaultValue = TEXT("LeftMouseButton");
    auto* Blocked = Call(Graph, Math::StaticClass(), TEXT("BooleanOR"));
    Wire(Out(IsAnalog), Pin(Blocked, TEXT("A")));
    Wire(Out(IsFire), Pin(Blocked, TEXT("B")));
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
    auto* Hide = Out(Call(Graph, UCheckBox::StaticClass(), TEXT("IsChecked"), nullptr, Read(Graph, TEXT("HideBadge"))));
    Write = WriteSetting(Graph, Write, SaveClass, Saved, SettingsFields[3], Hide);
    auto* Large = Out(Call(Graph, UCheckBox::StaticClass(), TEXT("IsChecked"), nullptr, Read(Graph, TEXT("LargeControl"))));
    Write = WriteSetting(Graph, Write, SaveClass, Saved, SettingsFields[4], Large);
    for (const auto& M : Minerals)
        Write = WriteSetting(Graph, Write, SaveClass, Saved, M.Disabled, InvertMineral(Graph, MineralChecked(Graph, M)));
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
    auto* Start = VeinPageEvent(Graph, UUserWidget::StaticClass(), TEXT("Construct"));
    RefreshVeinPage(Graph, MineralArt(Graph, SwitchVeinPanel(Graph, Start, false)), CaveClass, SaveClass);
    RefreshVeinPage(Graph, VeinPageEvent(Graph, Interface, TEXT("HubPageOpened")), CaveClass, SaveClass);
    auto Bind = [&](const TCHAR* Id, UClass* Class, const TCHAR* Delegate) {
        auto* EventNode = Node<UK2Node_ComponentBoundEvent>(Graph);
        EventNode->InitializeComponentBoundEventParams(FindFProperty<FObjectProperty>(BP->GeneratedClass, Id),
            FindFProperty<FMulticastDelegateProperty>(Class, Delegate));
        EventNode->AllocateDefaultPins();
        return Then(EventNode);
    };
    auto Click = [&](const TCHAR* Id) { return Bind(Id, UButton::StaticClass(), TEXT("OnClicked")); };
    auto Boolean = [&](bool Value) {
        auto* Literal = Call(Graph, System::StaticClass(), TEXT("MakeLiteralBool"));
        Pin(Literal, TEXT("Value"))->DefaultValue = Value ? TEXT("true") : TEXT("false");
        return Out(Literal);
    };
    auto Changed = [&](UEdGraphPin* Exec) {
        return SetVeinLabel(Graph, Exec, StatusLabel, TEXT("Unsaved changes"), TEXT("尚未应用"));
    };
    ApplyVeinPage(Graph, Click(ApplyControl), CaveClass, SaveClass);
    Changed(SetVeinKey(Graph, Click(TEXT("ResetKey")), nullptr));
    auto* Reset = SetVeinKey(Graph, Click(TEXT("ResetAll")), nullptr);
    Reset = SetVeinPair(Graph, Reset, TEXT("HoldControl"), ToggleControl, Boolean(false));
    Reset = SetVeinPair(Graph, Reset, TEXT("ShowBadge"), TEXT("HideBadge"), Boolean(false));
    auto* Steps = Node<UK2Node_ExecutionSequence>(Graph);
    Steps->AllocateDefaultPins();
    Wire(Changed(ShowMinerals(Graph, Reset, true)), Pin(Steps, TEXT("execute")));
    ShowModeHint(Graph, Steps->GetThenPinGivenIndex(0), Boolean(false));
    auto* Host = Out(Call(Graph, System::StaticClass(), TEXT("IsServer")));
    auto* DefaultCap = Call(Graph, USpinBox::StaticClass(), TEXT("SetValue"),
        When(Graph, Steps->GetThenPinGivenIndex(1), Host), Read(Graph, CapControl));
    Pin(DefaultCap, TEXT("NewValue"))->DefaultValue = StockMemberLimit;
    SetVeinPair(Graph, Then(DefaultCap), TEXT("StandardControl"), TEXT("LargeControl"), Boolean(false));
    for (bool Second : {false,true})
    {
        auto BindPair = [&](const TCHAR* Left, const TCHAR* Right) {
            auto* Choice = Bind(Second ? Right : Left, UCheckBox::StaticClass(), TEXT("OnCheckStateChanged"));
            return Changed(SetVeinPair(Graph, Choice, Left, Right, Boolean(Second)));
        };
        ShowModeHint(Graph, BindPair(TEXT("HoldControl"), ToggleControl), Boolean(Second));
        BindPair(TEXT("ShowBadge"), TEXT("HideBadge"));
        BindPair(TEXT("StandardControl"), TEXT("LargeControl"));
        auto* Delta = Call(Graph, Math::StaticClass(), TEXT("Add_FloatFloat"));
        Wire(Out(Call(Graph, USpinBox::StaticClass(), TEXT("GetValue"), nullptr, Read(Graph, CapControl))),
            Pin(Delta, TEXT("A")));
        Pin(Delta, TEXT("B"))->DefaultValue = Second ? TEXT("1.0") : TEXT("-1.0");
        auto* Adjust = Call(Graph, USpinBox::StaticClass(), TEXT("SetValue"),
            Click(Second ? TEXT("More") : TEXT("Less")), Read(Graph, CapControl));
        Wire(Out(Delta), Pin(Adjust, TEXT("NewValue")));
    }
    Changed(Bind(CapControl, USpinBox::StaticClass(), TEXT("OnValueChanged")));
    Changed(Bind(KeyControl, UInputKeySelector::StaticClass(), TEXT("OnKeySelected")));
    auto Check = [&](const TCHAR* Name) { return Bind(Name, UCheckBox::StaticClass(), TEXT("OnCheckStateChanged")); };
    SwitchVeinPanel(Graph, Check(TEXT("GeneralTab")), false);
    SwitchVeinPanel(Graph, Check(TEXT("MineralsTab")), true);
    Changed(ShowMinerals(Graph, Click(TEXT("EnableAll")), true));
    Changed(ShowMinerals(Graph, Click(TEXT("DisableAll")), false));
    for (const auto& M : Minerals)
        Changed(MineralStatus(Graph, Check(*M.Widget(TEXT("Allow"))), M));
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
