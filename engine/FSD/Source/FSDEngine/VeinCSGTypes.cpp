// Supply the editor's CSG builder stand-in. Shipping provides all runtime types.
#include "VeinCSGTypes.h"

#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, FSDEngine);

// Construct an editor scene root for the diagnostic Blueprint components.
ACSGBuilder::ACSGBuilder()
{
    CSGRoot = CreateDefaultSubobject<UCSGGroupComponent>(TEXT("CSGRoot"));
    SetRootComponent(CSGRoot);
}
