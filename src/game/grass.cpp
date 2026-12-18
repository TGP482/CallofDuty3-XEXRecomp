// Grass. Off, the fields of blades are not drawn; tufts placed as models stay.
#include "common/settings.h"
#include "xdk/hle.h"

PPC_EXTERN_FUNC(__imp__sub_823F2DB0);

// (grass): queues the frame's grass draws
PPC_FUNC(sub_823F2DB0) {
    if (cod3::Get().grass) __imp__sub_823F2DB0(ctx, base);
}
