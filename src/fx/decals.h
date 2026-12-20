#pragma once

namespace Decals
{
    extern "C" void FixDecalOverlayManager();
    extern "C" void IncreaseOverlayBoundingBox();
    extern "C" void PreventCullingDecals();
    extern "C" void GetCurrentMaterial();
    extern "C" void ColourDecals();
    extern "C" void CheckOverlayBounds();
    extern "C" void FlipOverlayDiagonal();
}