// mirrorhooks.h - the D3D12 device hooks of the two upload mirrors: CbvMirror (upmirror.h: CreateConstantBufferView, heap types) and
// SceneBufMirror (scenemirror.h: CreateShaderResourceView, which buffers sit in system memory). Installed only when one of them is
// on, on the device the Pso tool reports, before the engine creates a heap.
#pragma once
#include <cstdint>

#include "lever.h"

namespace mirrorhooks {

void Boot(uintptr_t base, const wchar_t* iniPath, lever::LogFn log);  // reads both mirrors' keys; before the engine's device exists
bool ViewSource(uint64_t* va);  // inside a redirected view creation on this thread: the address the game asked for
void Tick1s();  // stats thread, every second: CbvMirror's auto decision inputs, its 30 s line

}  // namespace mirrorhooks
