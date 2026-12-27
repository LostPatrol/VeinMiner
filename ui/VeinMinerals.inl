// Stable opt-out fields keep missing preferences enabled in older SaveGames.
struct FVeinMineral
{
    const TCHAR* Ore;
    const TCHAR* Disabled;
    const TCHAR* Icon;
    const TCHAR* English;
    const TCHAR* Chinese;
    FString Widget(const TCHAR* Prefix) const { return FString(Prefix) + Ore; }
};

constexpr FVeinMineral Minerals[] = {
    {TEXT("Nitra"), TEXT("SkipNitra"), TEXT("Nitra"), TEXT("Nitra"), TEXT("硝石")},
    {TEXT("Gold"), TEXT("SkipGold"), TEXT("Gold"), TEXT("Gold"), TEXT("黄金")},
    {TEXT("Gold_Melted"), TEXT("SkipCrassus"), TEXT("Gold"), TEXT("Melted Gold"), TEXT("熔化金块")},
    {TEXT("Generic_Morkite"), TEXT("SkipMorkite"), TEXT("Morkite"), TEXT("Morkite"), TEXT("墨菱石")},
    {TEXT("Hollomite"), TEXT("SkipHollomite"), TEXT("hollomite"), TEXT("Hollomite"), TEXT("容和石")},
    {TEXT("Dystrum"), TEXT("SkipDystrum"), TEXT("Dystrum"), TEXT("Dystrum"), TEXT("异镝")},
    {TEXT("Bismor"), TEXT("SkipBismor"), TEXT("Bismor"), TEXT("Bismor"), TEXT("蜂母石")},
    {TEXT("Croppa"), TEXT("SkipCroppa"), TEXT("Croppa"), TEXT("Croppa"), TEXT("铜矿")},
    {TEXT("Magnite"), TEXT("SkipMagnite"), TEXT("Magnite"), TEXT("Magnite"), TEXT("吸铁石")},
    {TEXT("Umanite"), TEXT("SkipUmanite"), TEXT("Umanite"), TEXT("Umanite"), TEXT("乌玛石")},
    {TEXT("Phazyonite"), TEXT("SkipPhazyonite"), TEXT("Phasyonite"), TEXT("Phazyonite"), TEXT("方晶辉石")}
};
