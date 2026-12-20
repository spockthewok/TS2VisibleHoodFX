#include "fx/roads.h"
#include "hooking.h"
#include "TS2/base.h"
#include "TS2/cTSSGSystem.h"
#include "TS2/cTSNHoodOccupant.h"
#include <cmath>
#include <numbers>

namespace
{
    constexpr DWORD CreateSceneGraphNodeForRoadOccupantWithModel_Exit_1 = 0xAD2113;
    constexpr DWORD CreateSceneGraphNodeForRoadOccupantWithModel_Exit_2 = 0xAD2151;
    constexpr DWORD CreateSceneGraphNodeForRoadOccupantWithModel_Exit_3 = 0xAD2179;
    constexpr DWORD CreateMergedRoadGeometry_Exit_1 = 0xAD55EE;
    constexpr DWORD CreateMergedRoadGeometry_Exit_2 = 0xAD55F3;

    const BYTE ecxReg[] = {0x4E, 0x51};
    const BYTE roadSkip[] = {0x55,                    // PUSH EBP
                             0x57,                    // PUSH EDI
                             0x74, 0x4A,              // JZ 0xAD54F4
                             0x90, 0x90, 0x90, 0x90}; // NOP
}

// Creates neighbourhood bridges in lot view
namespace Roads
{
    // cNHoodOccupantManager::CreateMergedRoadGeometry
    // Changes jump location for lots from early exit to bridge setup
    // We skip road occupant creation as lot skirt has its own road variants
    // Two push instructions moved before jump to account for this (preserves stack layout)
    static void CreateLotBridges()
    {
        Hooking::WriteToMemory((0x6D54A6 + Module::base), roadSkip, sizeof(roadSkip));
    }

    // cNHoodOccupantManager::CreateMergedRoadGeometry
    // Prevents register storing occupant manager object being overwritten
    // Important as we need to check one of its vars for SkipRoadsDestructor()
    static void PreserveOccupantManager()
    {
        // MOV ESI,[ESI+0x64] -> MOV ECX,[ESI+0x64]
        Hooking::WriteToMemory((0x6D559F + Module::base), &ecxReg[0], sizeof(ecxReg[0]));
        // PUSH ESI -> PUSH ECX
        Hooking::WriteToMemory((0x6D55A6 + Module::base), &ecxReg[1], sizeof(ecxReg[1]));
    }

    // cNHoodOccupantManager::CreateMergedRoadGeometry
    // Skips road occupant vector destructor when loading a lot
    // Game would crash here without this as our lot path skips constructor
    static void __declspec(naked) SkipRoadsDestructor()
    {
        __asm {
            mov al,[esi+0xC1] // bool inNeighbourhood
            test al,al
            jz LAB_Skip
            lea ecx,[esp+0x1C]
            mov [esp+0x30],-0x1
            jmp CreateMergedRoadGeometry_Exit_1
        LAB_Skip:
            jmp CreateMergedRoadGeometry_Exit_2
        }
    }

    static bool IsBridgeInBounds(cTSNHoodRoadOccupantWithModel *roadOccupant)
    {
        nTSSG::cTSSGSystem *system = *reinterpret_cast<nTSSG::cTSSGSystem **>(0x1478F10);
        nTSSG::cLotSkirt *lotSkirt = system->LotSkirt();

        if (!roadOccupant || !lotSkirt)
            return false;

        cRZRect *bounds = const_cast<cRZRect *>(lotSkirt->GetBounds());

        return IsOccupantInBounds(roadOccupant - 0x98, bounds, false);
    }

    // cNHoodOccupantManager::CreateSceneGraphNodeForRoadOccupantWithModel
    // Translates bridge positioning to match world coordinates in lot view
    // Game uses same approach for props and flora
    // Skips adding bridge piece if it lies outside current view distance bounds
    // We check bounds before translation so coords are still in range of 0-nhoodSize
    static void __declspec(naked) TranslateBridgesToLot()
    {
        __asm {
            mov [esp+0x54],eax
            mov edx,[esp+0x4] // cNHoodOccupantManager object
            mov al,[edx+0xC1]
            test al,al
            jnz LAB_Continue
            pushad
            push edi
            call IsBridgeInBounds
            add esp,0x4
            test al,al
            popad
            jz LAB_Skip
            pushad
            lea eax,[esp+0x6C]
            push eax
            call OffsetPositionToLot
            add esp,0x4
            popad
        LAB_Continue:
            mov edx,[ecx]
            jmp CreateSceneGraphNodeForRoadOccupantWithModel_Exit_1
        LAB_Skip:
            jmp CreateSceneGraphNodeForRoadOccupantWithModel_Exit_3
        }
    }

    // This does something similar to nGZNumerics::EulerToQuaternion used by props and flora
    // We need our own function as bridge orientation is already in quaternion form
    static void SetRotation(cQuaternion *orientation, const UINT rotation)
    {
        float degrees = rotation * 90.0f;
        float radians = degrees * (std::numbers::pi / 180.0f);

        float currX = orientation->x;
        float currY = orientation->y;
        float currZ = orientation->z;
        float currW = orientation->w;

        float rotX = 0.0f;
        float rotY = 0.0f;
        float rotZ = sinf(radians * 0.5f);
        float rotW = cosf(radians * 0.5f);

        orientation->x = (currX * rotW) + (currW * rotX) + (currZ * rotY) - (currY * rotZ);
        orientation->y = (currY * rotW) - (currZ * rotX) + (currW * rotY) + (currX * rotZ);
        orientation->z = (currZ * rotW) + (currY * rotX) - (currX * rotY) + (currW * rotZ);
        orientation->w = (currW * rotW) - (currX * rotX) - (currY * rotY) - (currZ * rotZ);
    }

    // cNHoodOccupantManager::CreateSceneGraphNodeForRoadOccupantWithModel
    // Orients bridges to match current world rotation
    static void __declspec(naked) RotateBridges()
    {
        __asm {
            pushad
            mov edx,[esp+0x24]
            push [edx+0xC4] // Scene rotation (0/1/2/3)
            lea edx,[esp+0x7C] // Bridge cQuaternion
            push edx
            call SetRotation
            add esp,0x8
            popad
            mov ecx,[esp+0x8C]
            jmp CreateSceneGraphNodeForRoadOccupantWithModel_Exit_2
        }
    }

    void EnableNHoodBridgesInLot()
    {
        CreateLotBridges();
        PreserveOccupantManager();
        Hooking::MakeJMP((0x6D55E2 + Module::base), (DWORD)SkipRoadsDestructor, 12);
        Hooking::MakeJMP((0x6D210D + Module::base), (DWORD)TranslateBridgesToLot, 6);
        Hooking::MakeJMP((0x6D214A + Module::base), (DWORD)RotateBridges, 7);
    }
}