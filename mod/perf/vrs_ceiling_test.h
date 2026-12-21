// vrs_ceiling_test.h - test seam of the VRS ceiling unit (tests/vrs_ceiling_test.cpp): the internal state and steps
// behind vrs_ceiling.h. Production code includes vrs_ceiling.h only.
#pragma once
#include "vrs_ceiling.h"

namespace vrsceil {

extern volatile unsigned g_vrsLayouts;
extern volatile int g_vrsRate;
extern volatile bool g_vrsSkipSkinned, g_vrsKeepCharacters;
extern volatile LONG g_vrsSampleState, g_vrsSampleCount;
extern volatile LONG64 g_vrsLists, g_vrsDraws, g_vrsIndirect, g_vrsMiss, g_vrsObserved, g_vrsTagged;

void VrsDiagDraw(const vrsselect::Meta& m, unsigned reason, unsigned bound, bool known, bool indirect);
void VrsReportDraws();
void VrsReportSignatures();
template <int S> HRESULT STDMETHODCALLTYPE VrsReset(ID3D12GraphicsCommandList* list, ID3D12CommandAllocator* allocator,
                                                   ID3D12PipelineState* pso);

}  // namespace vrsceil
